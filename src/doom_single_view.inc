#ifndef DOOM_SINGLE_VIEW_IMPLEMENTATION
#define DOOM_SINGLE_VIEW_IMPLEMENTATION
/* Private metadata builder for the opt-in single-view experiment.
 * Native simulation and the stable distribution remain independent. */
static bool SingleViewSpritePointer(unsigned p) {
    return p>=0x5a8e && p<0x6f06 &&
        (p<0x6966 ? (p-0x5a8e)%38==0 : (p-0x6966)%8==0);
}
static int SingleViewMultiply(int a,int b) {
    int32_t product=a*b;
    return product>=0 ? product/32768 : -((-product+32767)/32768);
}

#ifdef DOOM_SINGLE_VIEW_PROBE
static unsigned single_view_host_sectors[280],single_view_host_lights[280],single_view_host_adjust[280];
#endif
static bool SingleViewCollectSprites(DoomResolutionScene *scene,const uint8_t *ram,
    const uint8_t *rom,size_t size,double half_width) {
    const uint8_t table_code[]={0x3f,0x85,0xf1,0x9b,0xfe};
    const uint8_t light_code[]={0xa0,0x67,0x3d,0x40};
    if(size<0x200000 || memcmp(rom+0x46a7,table_code,sizeof(table_code)))return false;
    if(memcmp(rom+0x5401,light_code,sizeof(light_code)))return false;
    unsigned sectors=ReadWord(ram,kSectorCount);if(!sectors || sectors>205)return false;
    int sine=(int16_t)ReadWord(ram,0x0e),cosine=(int16_t)ReadWord(ram,0x10);
    unsigned own=CameraObject(ram);bool seen[280]={0};scene->sprite_count=0;
    for(unsigned sector=0;sector<sectors;sector++) {
        unsigned link=ReadWord(ram,kSectorData+sector*kSectorSize+12);
        for(unsigned visits=0;link && visits<280;visits++) {
            if(!SingleViewSpritePointer(link))return false;
            unsigned index=link<0x6966 ? (link-0x5a8e)/38 : 100+(link-0x6966)/8;
            if(index>=280 || seen[index])return false;
            seen[index]=true;unsigned object=link;link=ReadWord(ram,link);
            if(object==own || !(ram[object+4]&0x80))continue;
            unsigned type=ram[object+5];if(type>=70)return false;
            const uint8_t *data=rom+0x1bfe9a+type*5;
            unsigned flags=DoomResolutionWord(data),image_number;
            if(flags&0x400) {
                if(object>=0x6966)return false;
                image_number=ram[object+23];
            } else image_number=data[4]+((flags&0x300)?ram[5+((flags>>8)&3)]:0);
            if(image_number>=232)return false;
            unsigned image=0x81d0+DoomResolutionWord(rom+0x1a8000+image_number*2);
            if(0x1a0000+image+2>size)return false;
            unsigned height=rom[0x1a0000+image],width=rom[0x1a0001+image];
            if(!height || !width)continue;
            double wx,wy,z;
            if(ram[object+4]&0x40) {
                if(object>=0x6966)return false;
                wx=DoomResolutionSigned(ram+object+8);wy=DoomResolutionSigned(ram+object+12);
                z=DoomResolutionSigned(ram+object+14);
            } else {
                unsigned address=DoomResolutionRomAddress(ram[0x98],ReadWord(ram,object+6));
                if(address+4>size)return false;
                wx=DoomResolutionSigned(rom+address);wy=DoomResolutionSigned(rom+address+2);
                z=DoomResolutionSigned(scene->sectors+sector*kSectorSize+2);
            }
            int vx=(int16_t)((int)wx-DoomResolutionSigned(ram+kViewX));
            int vy=(int16_t)((int)wy-DoomResolutionSigned(ram+kViewY));
            /* Match the native signed FMULT/ROL rotation, including the
             * separate rounding of each product and 16-bit destinations. */
            double x=(int16_t)(SingleViewMultiply(vx,cosine)-SingleViewMultiply(vy,sine));
            double depth=(int16_t)(SingleViewMultiply(vx,sine)+SingleViewMultiply(vy,cosine));
            if(depth<4 || depth>=7168)continue;
            unsigned aspect_depth=(unsigned)depth+((unsigned)depth>>2);
            unsigned pixel_integer=128/aspect_depth;
            unsigned pixel_fraction=((128%aspect_depth)*32768)/aspect_depth;
            int projected_x=(int)pixel_integer*(int)x+SingleViewMultiply((int)x,(int)pixel_fraction);
            unsigned diameter=pixel_integer*width+((pixel_fraction*width)>>15);
            double left=108+projected_x-(int)(diameter>>1);
            DoomResolutionSprite candidate;
            DoomResolutionSprite *sprite=&candidate;
            *sprite=(DoomResolutionSprite){0};sprite->identity=object;sprite->image=image;
            sprite->width=width;sprite->height=height;sprite->x=x;sprite->depth=depth;
            sprite->bottom=z-DoomResolutionSigned(ram+kViewZ);sprite->screen_left=left;
            /* Retail LightAdjust follows WeaponLight at $67. $ce is a BSP
             * clipping temporary, not a lighting variable. The native source
             * layout also places AutoMapScale immediately after it at $68. */
            unsigned bright=scene->sectors[sector*kSectorSize+1];
#ifdef DOOM_SINGLE_VIEW_PROBE
            single_view_host_sectors[index]=sector;single_view_host_lights[index]=bright;
            single_view_host_adjust[index]=ram[0x67];
#endif
            bright=bright>ram[0x67]?bright-ram[0x67]:0;
            unsigned dark=bright+(bright>>1)+(bright>>2);if(dark>255)dark=255;
            if(flags&0x1000)bright=dark=0;
            else if(flags&0x800) {
                unsigned glow=(ReadWord(ram,0x16)*4)&0x70;
                if(glow>=0x40)glow=0x70-glow;
                bright=dark=glow*2;
            }
            int range=(int)dark-(int)bright;
            unsigned distance=(unsigned)depth;
            unsigned scale_integer=128/distance;
            unsigned scale_fraction=((128%distance)*32768)/distance;
            int level=(int)dark-(int)(scale_integer*range+((scale_fraction*range)>>15))+(range>>2);
            if(level<(int)bright)level=bright;if(level>(int)dark)level=dark;
            sprite->map=scene->invulnerable ? 0xfe : 0xde + (level>>3);
            if((flags&0x400) && DoomRotationsEnabled())DoomResolutionRotateSprite(sprite,ram,0x10000,rom,size);
            if(sprite->screen_left>110+half_width || sprite->screen_left+sprite->width*DOOM_FOCAL/depth<106-half_width)continue;
            if(scene->sprite_count>=DOOM_RES_SPRITES)return false;
            scene->sprites[scene->sprite_count++]=*sprite;
        }
        if(link)return false;
    }
    for(unsigned i=1;i<scene->sprite_count;i++) {
        DoomResolutionSprite sprite=scene->sprites[i];unsigned j=i;
        while(j && scene->sprites[j-1].depth<sprite.depth) {
            scene->sprites[j]=scene->sprites[j-1];j--;
        }
        scene->sprites[j]=sprite;
    }
    return true;
}

#endif
