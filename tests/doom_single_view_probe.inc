/* Compare complete map-edge recovery with three-view geometry, native
 * sprite metadata, and the center sprites' complete occluded raster. */
#include "doom_single_view_sprites.inc"
static void CheckSingleViewSpriteCapacity(void) {
    uint8_t *ram=malloc(s.snapshot.ram_size),*rom=malloc(s.snapshot.rom_size);
    DoomResolutionScene *scene=calloc(1,sizeof(*scene));CHECK(ram && rom && scene);
    memcpy(ram,s.ram,s.snapshot.ram_size);memcpy(rom,s.snapshot.rom,s.snapshot.rom_size);
    WriteWord(ram,kSectorCount,1);WriteWord(ram,kSectorData+12,0x6966);
    WriteWord(ram,kViewX,0);WriteWord(ram,kViewY,0);WriteWord(ram,kViewZ,42);
    WriteWord(ram,0x0e,0x7fff);WriteWord(ram,0x10,0);ram[0x67]=0;ram[0x98]=0x50;
    WriteWord(rom,0x100100,128);WriteWord(rom,0x100102,0);
    scene->view_z=42;scene->sectors[1]=127;WriteWord(scene->sectors,4,128);
    for(unsigned i=0;i<90;i++) {
        unsigned object=0x6966+i*8;
        WriteWord(ram,object,i<89 ? object+8 : 0);ram[object+4]=0x80;ram[object+5]=39;
        WriteWord(ram,object+6,0x0100);
    }
    CHECK(SingleViewCollectSprites(scene,ram,rom,s.snapshot.rom_size,151));
    CHECK(scene->sprite_count==90);
    printf("Single-view capacity: 90 live fixed sprites retained beyond the old 84-sprite combined capacity\n");
    free(ram);free(rom);free(scene);
}
static void CheckSingleViewGeometryScenario(Camera camera,double fraction) {
    CheckSingleViewSpriteCapacity();
    DoomResolutionScene *reference=calloc(1,sizeof(*reference));
    DoomResolutionScene *single=calloc(1,sizeof(*single));
    uint8_t *center_ram=malloc(s.snapshot.ram_size);
    bool reduced_oracle=getenv("DOOM_SINGLE_VIEW_REDUCED_ORACLE")!=NULL;
    DoomResolutionScene *reduced_views=reduced_oracle?calloc(3,sizeof(*reduced_views)):NULL;
    uint8_t *reduced_ram=reduced_oracle?malloc(s.snapshot.ram_size):NULL;
    uint64_t reduced_instructions=0,message_pixels_checked=0;
    uint8_t message_reference[DOOM_VIEW_WIDTH*DOOM_VIEW_HEIGHT];
    if(reduced_oracle)CHECK(reduced_views && reduced_ram);
    const unsigned width=604,scale=2,height=224*scale;
    uint32_t *pictures[4]={calloc(width*height,4),calloc(width*height,4),calloc(width*height,4),calloc(width*height,4)};
    CHECK(reference && single && center_ram && pictures[0] && pictures[1] && pictures[2] && pictures[3]);
    bool visible[144];memset(visible,1,sizeof(visible));
    for(unsigned y=0;y<144;y++)for(unsigned c=0;c<256;c++)
        s.palettes[y][c]=0xff000000u|c|(((c*37)&255)<<8)|(((c*83)&255)<<16);
    unsigned poses=0,missing=0,reference_edges=0,different_pixels=0;
    unsigned sprite_gate_failures=0,sprites_checked=0,sprites_missing=0,image_mismatches=0,light_mismatches=0;
    unsigned valid_lighting=0,untraced_sprites=0;
    unsigned center_checked=0,center_position_mismatches=0,center_anchor_mismatches=0;
    unsigned rotated_checked=0;
    unsigned side_checked=0;
    double side_x_error=0,side_depth_error=0;
    unsigned reference_failures=0;
    uint64_t compared_pixels=0,colored_pixels=0;
    uint64_t sprite_raster_differences=0,sprite_covered_pixels=0;
    s.resolution_scale=2;s.widescreen=true;
    const double fractions[]={0,0.25,0.5,0.75,1};
    unsigned phase_count=getenv("DOOM_SINGLE_VIEW_QUICK")?1:sizeof(fractions)/sizeof(*fractions);
    for(unsigned phase=0;phase<phase_count;phase++) {
    fraction=fractions[phase];
    for(int dy=-1024;dy<=1024;dy+=512)for(int dx=-1024;dx<=1024;dx+=512) {
        unsigned sector;int x=camera.x+dx,y=camera.y+dy;
        if(!PresentationPointSector(s.ram,s.snapshot.rom,s.snapshot.rom_size,x,y,&sector))continue;
        int floor=(int16_t)ReadWord(s.ram,kSectorData+sector*kSectorSize+2);
        int ceiling=(int16_t)ReadWord(s.ram,kSectorData+sector*kSectorSize+4);
        if(ceiling-floor<56)continue;
        for(unsigned heading=0;heading<4;heading++) {
            Camera pose={(int16_t)x,(int16_t)y,(int16_t)(floor+42),(uint16_t)(camera.angle+heading*0x4000)};
            memset(single_view_lights,0,sizeof(single_view_lights));
            for(unsigned view=0;view<3;view++)memset(s.resolution_scenes[view].sprites,0,sizeof(s.resolution_scenes[view].sprites));
            if(!RenderCamera(pose,fraction,0,s.pictures[0],true)) { reference_failures++;continue; }
            memcpy(message_reference,s.message_pixels,sizeof(message_reference));
            memcpy(center_ram,s.work_ram,s.snapshot.ram_size);
            if(!RenderCamera(pose,fraction,-0x2000,s.pictures[1],true) ||
               !RenderCamera(pose,fraction,0x2000,s.pictures[2],true)) { reference_failures++;continue; }
            DoomResolutionMergeViews(reference,s.resolution_scenes,center_ram,s.snapshot.rom,s.snapshot.rom_size);
            DoomResolutionRecoverEdges(reference,s.resolution_scenes,center_ram,s.snapshot.rom,s.snapshot.rom_size);
            unsigned counts[2]={s.resolution_scenes[1].count,s.resolution_scenes[2].count};
            s.resolution_scenes[1].count=s.resolution_scenes[2].count=0;
            DoomResolutionMergeViews(single,s.resolution_scenes,center_ram,s.snapshot.rom,s.snapshot.rom_size);
            DoomResolutionRecoverEdges(single,s.resolution_scenes,center_ram,s.snapshot.rom,s.snapshot.rom_size);
            s.resolution_scenes[1].count=counts[0];s.resolution_scenes[2].count=counts[1];
            DoomResolutionMergeSprites(reference,s.resolution_scenes);
            if(reduced_oracle) {
                RenderJob job={0};job.camera=pose;job.fraction=fraction;
                job.picture=s.pictures[0];job.ram=reduced_ram;
                PrepareRenderJob(&job);job.inputs.widescreen=true;
                job.inputs.reduced_build=getenv("DOOM_SINGLE_VIEW_REDUCED_BUILD")?
                    (unsigned)strtoul(getenv("DOOM_SINGLE_VIEW_REDUCED_BUILD"),NULL,10):1;
                job.resolution_scene=&reduced_views[0];
                ExecuteRenderJob(&job);CHECK(job.success && job.host_world);
                CHECK(!memcmp(message_reference,s.message_pixels,sizeof(message_reference)));
                for(unsigned pixel=0;pixel<sizeof(message_reference);pixel++)message_pixels_checked+=message_reference[pixel]!=0;
                reduced_instructions+=job.instructions;
                DoomResolutionMergeViews(single,reduced_views,reduced_ram,s.snapshot.rom,s.snapshot.rom_size);
                unsigned unsupported=0;
                DoomResolutionRecoverEdgesChecked(single,reduced_views,reduced_ram,s.snapshot.rom,s.snapshot.rom_size,&unsupported);
                CHECK(!unsupported);
                memcpy(center_ram,reduced_ram,s.snapshot.ram_size);
            }
            if(!SingleViewCollectSprites(single,center_ram,s.snapshot.rom,s.snapshot.rom_size,151))sprite_gate_failures++;
            else for(unsigned i=0;i<reference->sprite_count;i++) {
                const DoomResolutionSprite *sprite=&reference->sprites[i];
                if(sprite->screen_left>259 || sprite->screen_left+sprite->width*DOOM_FOCAL/sprite->depth<-43)continue;
                sprites_checked++;unsigned j;
                for(j=0;j<single->sprite_count;j++)if(single->sprites[j].identity==sprite->identity)break;
                if(j==single->sprite_count){sprites_missing++;continue;}
                const DoomResolutionSprite *other=&single->sprites[j];
                if(sprite->rotation) { CHECK(other->rotation==sprite->rotation);rotated_checked++; }
                bool native_center=false;
                for(unsigned k=0;k<s.resolution_scenes[0].sprite_count;k++)if(s.resolution_scenes[0].sprites[k].identity==sprite->identity) {
                    native_center=true;
                    center_checked++;
                    center_position_mismatches+=sprite->x!=other->x || sprite->depth!=other->depth || sprite->bottom!=other->bottom;
                    center_anchor_mismatches+=sprite->screen_left!=other->screen_left;
                    break;
                }
                if(!native_center) {
                    /* Independent side-camera observations transformed back
                     * into the output camera bound placement error. Their
                     * separately rounded GSU products prevent bit equality. */
                    side_checked++;
                    side_x_error=fmax(side_x_error,fabs(sprite->x-other->x));
                    side_depth_error=fmax(side_depth_error,fabs(sprite->depth-other->depth));
                }
                image_mismatches+=sprite->image!=other->image || sprite->width!=other->width || sprite->height!=other->height;
                unsigned light_index=sprite->identity<0x6966?(sprite->identity-0x5a8e)/38:100+(sprite->identity-0x6966)/8;
                unsigned light_view=0;
                for(;light_view<3;light_view++) {
                    unsigned k;for(k=0;k<s.resolution_scenes[light_view].sprite_count;k++)if(s.resolution_scenes[light_view].sprites[k].identity==sprite->identity)break;
                    if(k<s.resolution_scenes[light_view].sprite_count)break;
                }
                bool traced=light_index<280 && light_view<3 && single_view_lights[light_view][light_index].valid;
                if(traced && sprite->map>=0xde && sprite->map<=0xfe) {
                    valid_lighting++;
                    if(sprite->map!=other->map) {
                        if(light_mismatches<12) {
                            unsigned view=0;
                            for(;view<3;view++) {
                                unsigned k;for(k=0;k<s.resolution_scenes[view].sprite_count;k++)if(s.resolution_scenes[view].sprites[k].identity==sprite->identity)break;
                                if(k<s.resolution_scenes[view].sprite_count)break;
                            }
                            unsigned id=sprite->identity,index=id<0x6966?(id-0x5a8e)/38:100+(id-0x6966)/8;
                            SingleViewLightTrace trace=single_view_lights[view<3?view:0][index];
                            printf("sprite-light identity=%04x type=%u depth=%.3f native=%02x host=%02x trace=%u bright=%u dark=%u range=%u scale=%u+%u sector=%04x light=%u host_sector=%u host_light=%u adjust=%u view=%u host_depth=%.3f\n",
                                id,center_ram[id+5],sprite->depth,sprite->map,other->map,trace.valid,trace.bright,trace.dark,trace.range,trace.scale_integer,trace.scale_fraction,trace.sector,trace.sector_light,
                                single_view_host_sectors[index],single_view_host_lights[index],single_view_host_adjust[index],view,other->depth);
                        }
                        light_mismatches++;
                    }
                } else untraced_sprites++;
            }
            reference_edges+=reference->count;
            for(unsigned i=0;i<reference->count;i++) {
                const DoomResolutionSegment *edge=&reference->segments[i];bool found=false;
                for(unsigned j=0;j<single->count;j++) {
                    const DoomResolutionSegment *other=&single->segments[j];
                    if(edge->vertex[0]==other->vertex[0] && edge->vertex[1]==other->vertex[1] && edge->near_sector==other->near_sector){found=true;break;}
                }
                if(!found)missing++;
            }
            DoomResolutionScene *scenes[2]={reference,single};
            /* Compare the independently built center sprites against real
             * native sprite records, including wall occlusion and sampling.
             * Side cameras use a different projection, so they are not an
             * exact placement oracle for the coherent center camera. */
            for(unsigned which=0;which<2;which++) {
                unsigned kept=0;
                for(unsigned i=0;i<scenes[which]->sprite_count;i++) {
                    DoomResolutionSprite sprite=scenes[which]->sprites[i];
                    for(unsigned j=0;j<s.resolution_scenes[0].sprite_count;j++) {
                        const DoomResolutionSprite *native=&s.resolution_scenes[0].sprites[j];
                        unsigned index=native->identity<0x6966?(native->identity-0x5a8e)/38:100+(native->identity-0x6966)/8;
                        if(native->identity==sprite.identity && native->map>=0xde && native->map<=0xfe &&
                           index<280 && single_view_lights[0][index].valid) {
                            scenes[which]->sprites[kept++]=sprite;break;
                        }
                    }
                }
                scenes[which]->sprite_count=kept;
            }
            for(int look=-42;look<=42;look+=42) {
            for(unsigned which=0;which<2;which++) {
                scenes[which]->horizon_offset=look;
                DoomResolutionPrepareRays(scenes[which]);DoomResolutionPreparePlanes(scenes[which],scale);
                memset(pictures[which],0,width*height*4);
                for(unsigned column=0;column<width;column++) {
                    double rx=((column+0.5)/scale-(double)width/(2*scale));
                    double depths[144*scale];
                    DoomResolutionRasterColumn(scenes[which],s.snapshot.rom,s.snapshot.rom_size,
                        pose.angle,rx,rx/DOOM_FOCAL,1,column,scale,(uint8_t *)pictures[which],width*4,s.palettes,visible,depths);
                    for(unsigned y=23*scale;y<(23+144)*scale;y++)
                        pictures[which+2][y*width+column]=pictures[which][y*width+column];
                    DoomResolutionSprites(scenes[which],s.snapshot.rom,s.snapshot.rom_size,
                        rx/DOOM_FOCAL,1,column,scale,(uint8_t *)pictures[which+2],width*4,s.palettes,visible,depths);
                }
            }
            for(unsigned y=23*scale;y<(23+144)*scale;y++)for(unsigned x=0;x<width;x++) {
                different_pixels+=pictures[0][y*width+x]!=pictures[1][y*width+x];compared_pixels++;
                colored_pixels+=pictures[0][y*width+x]!=0xff000000u;
                sprite_raster_differences+=pictures[2][y*width+x]!=pictures[3][y*width+x];
                sprite_covered_pixels+=pictures[2][y*width+x]!=pictures[0][y*width+x];
            }
            }
            poses++;
        }
    }
    }
    printf("Single-view geometry research: poses=%u reference_edges=%u missing_edges=%u raster_pixels=%llu colored_pixels=%llu different_pixels=%u\n",
        poses,reference_edges,missing,(unsigned long long)compared_pixels,(unsigned long long)colored_pixels,different_pixels);
    CHECK(poses>=8);
    printf("Single-view oracle coverage: successful_poses=%u reference_replay_failures=%u\n",poses,reference_failures);
    CHECK(colored_pixels>compared_pixels/10);
    printf("Single-view sprite research: gate_failures=%u checked=%u missing=%u image_mismatches=%u valid_lighting=%u lighting_mismatches=%u untraced=%u; side placement requires gameplay review\n",
        sprite_gate_failures,sprites_checked,sprites_missing,image_mismatches,valid_lighting,light_mismatches,untraced_sprites);
    printf("Single-view center sprite placement: checked=%u position_mismatches=%u anchor_mismatches=%u\n",center_checked,center_position_mismatches,center_anchor_mismatches);
    printf("Single-view center sprite raster: compared=%llu covered=%llu different=%llu\n",
        (unsigned long long)compared_pixels,(unsigned long long)sprite_covered_pixels,(unsigned long long)sprite_raster_differences);
    CHECK(!different_pixels && !sprite_gate_failures && !sprites_missing && !image_mismatches && !light_mismatches);
    CHECK(!center_position_mismatches && !center_anchor_mismatches);
    CHECK(!sprite_raster_differences);
    if(getenv("DOOM_SINGLE_VIEW_NATIVE_ORACLE"))CHECK(sprite_covered_pixels>100);
    if(DoomRotationsEnabled()) { CHECK(rotated_checked>0);printf("Single-view imported rotation sprites checked=%u\n",rotated_checked); }
    printf("Single-view side-camera placement: checked=%u maximum_x_error=%.6f maximum_depth_error=%.6f map units\n",side_checked,side_x_error,side_depth_error);
    CHECK(side_checked>0 && side_x_error<4 && side_depth_error<4);
    if(reduced_oracle)printf("Reduced strip oracle passed: %u poses, instructions=%llu message_pixels_identical=%llu\n",poses,(unsigned long long)reduced_instructions,(unsigned long long)message_pixels_checked);
    if(getenv("DOOM_SINGLE_VIEW_MESSAGE_ORACLE"))CHECK(message_pixels_checked>100);
    free(reference);free(single);free(center_ram);
    for(unsigned i=0;i<4;i++)free(pictures[i]);
    free(reduced_views);free(reduced_ram);
}

static void CheckSingleViewGeometry(Camera camera,double fraction) {
    uint8_t saved_messages[8],saved_previous_messages[8];
    bool messages=getenv("DOOM_SINGLE_VIEW_MESSAGE_ORACLE")!=NULL;
    if(messages) {
        CHECK(!memcmp(s.snapshot.rom+0x65d0,"PICKED UP",9));
        CHECK(!memcmp(s.snapshot.rom+0x65da,"YOU GOT",7));
        memcpy(saved_messages,s.ram+0x1a,8);memcpy(saved_previous_messages,s.previous_ram+0x1a,8);
        for(unsigned n=0;n<3;n++)WriteWord(s.ram,0x1a+2*n,n?0xe5da:0xe5d0);
        WriteWord(s.ram,0x20,120);memcpy(s.previous_ram+0x1a,s.ram+0x1a,8);
    }
    CheckSingleViewGeometryScenario(camera,fraction);
    if(messages) {
        memcpy(s.ram+0x1a,saved_messages,8);memcpy(s.previous_ram+0x1a,saved_previous_messages,8);
    }
    if(!getenv("DOOM_SINGLE_VIEW_DYNAMIC"))return;
    uint8_t *current=malloc(s.snapshot.ram_size),*previous=malloc(s.snapshot.ram_size);
    CHECK(current && previous);
    memcpy(current,s.ram,s.snapshot.ram_size);
    memcpy(previous,s.previous_ram,s.snapshot.ram_size);
    const unsigned sectors=ReadWord(current,kSectorCount);
    CHECK(sectors && sectors<=205);
    for(unsigned scenario=0;scenario<3;scenario++) {
        memcpy(s.ram,current,s.snapshot.ram_size);
        memcpy(s.previous_ram,previous,s.snapshot.ram_size);
        unsigned changed=0;
        for(unsigned i=0;i<sectors;i++) {
            unsigned address=kSectorData+i*kSectorSize;
            int floor=(int16_t)ReadWord(current,address+2);
            int ceiling=(int16_t)ReadWord(current,address+4);
            if(scenario==0 && ceiling-floor<56) {
                WriteWord(s.ram,address+4,(uint16_t)(floor+128));
                WriteWord(s.previous_ram,address+4,(uint16_t)(floor+64));changed++;
            } else if(scenario==1 && ceiling-floor>96) {
                WriteWord(s.ram,address+2,(uint16_t)(floor+24));
                WriteWord(s.previous_ram,address+2,(uint16_t)floor);changed++;
            } else if(scenario==2 && ceiling-floor>96) {
                WriteWord(s.ram,address+4,(uint16_t)(ceiling-24));
                WriteWord(s.previous_ram,address+4,(uint16_t)ceiling);changed++;
            }
        }
        CHECK(changed);
        printf("Single-view dynamic sector scenario=%u changed=%u (synthetic door/floor/ceiling endpoints)\n",scenario,changed);
        CheckSingleViewGeometryScenario(camera,fraction);
    }
    memcpy(s.ram,current,s.snapshot.ram_size);
    memcpy(s.previous_ram,previous,s.snapshot.ram_size);
    free(current);free(previous);
}
