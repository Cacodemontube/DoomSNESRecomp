#include "doom_xband_level.h"
#include "doom_xband_settings.h"
#include "snes/superfx.h"
#include <string.h>
enum { Objects=0x5a8e,Stride=38,Count=DOOM_XBAND_MOVABLE_SLOTS,Fixed=Objects+Stride*Count,
       FixedCount=DOOM_XBAND_FIXED_SLOTS,Sectors=0x3080,SectorStride=14,Allocated=0x172,Processing=0x70b6 };
static unsigned Word(const SuperFx *fx,unsigned p) {
    return superfx_ram_peek(fx,(uint16_t)p)|(unsigned)superfx_ram_peek(fx,(uint16_t)(p+1))<<8;
}
static unsigned U16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void W16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void Put(SuperFx *fx,unsigned p,unsigned value) {
    for(unsigned i=0;i<2;i++) {
        uint8_t byte=(uint8_t)(value>>(8*i));fx->ram[p+i]=byte;
        if(fx->ramcl && fx->ramar==p+i)fx->ramdr=byte;
    }
}
static const uint8_t *Rom(const SuperFx *fx,unsigned bank,unsigned address,unsigned count) {
    if(address>65535 || count>65536-address)return NULL;
    unsigned offset;
    if(bank<0x40) {
        /* Do not allow a LoROM half-bank read to cross its mirrored boundary. */
        if(count>0x8000-(address&0x7fff))return NULL;
        offset=(bank<<15)|(address&0x7fff);
    } else if(bank<0x60)offset=((bank-0x40)<<16)|address;
    else return NULL;
    return offset<=fx->rom_size && count<=fx->rom_size-offset?fx->rom+offset:NULL;
}
int DoomXbandLevelRead(const SuperFx *fx,DoomXbandLevel *out) {
    if(!out || !DoomXbandEngineSupported(fx))return 0;
    DoomXbandLevel level={0};unsigned bank=superfx_ram_peek(fx,0x98),p=Word(fx,0x9c);
    for(unsigned n=0;n<4096;n++) {
        const uint8_t *record=Rom(fx,bank,p,2);if(!record)return 0;
        if(!U16(record)){*out=level;return 1;}
        unsigned type=record[1],size=type<=5?8:6;
        record=Rom(fx,bank,p,size);if(!record)return 0;
        if(type<=4) {
            DoomXbandStart start={(int16_t)U16(record+2),(int16_t)U16(record+4),(uint16_t)U16(record+6)};
            if(type<4) {
                if(level.player_mask&(1u<<type))return 0;
                level.players[type]=start;level.player_mask|=1u<<type;
            } else {
                if(level.deathmatch_count==DOOM_XBAND_MAX_STARTS)return 0;
                level.deathmatch[level.deathmatch_count++]=start;
            }
        }
        level.object_count++;p+=size;
    }
    return 0;
}
int DoomXbandLevelMultiplayerAudit(const SuperFx *fx,unsigned skill,unsigned mode,unsigned *expected,unsigned *allocated) {
    if(!expected || !allocated || mode>DOOM_XBAND_COOPERATIVE || (skill!=1 && skill!=2 && skill!=4) || !DoomXbandEngineSupported(fx))return 0;
    unsigned bank=superfx_ram_peek(fx,0x98),p=Word(fx,0x9c),want=0,found=0;
    uint8_t used[Count]={0};
    for(unsigned n=0;n<4096;n++) {
        const uint8_t *record=Rom(fx,bank,p,2);if(!record)return 0;
        if(!U16(record)){*expected=want;*allocated=found;return 1;}
        unsigned type=record[1],size=type<=5?8:6;
        record=Rom(fx,bank,p,size);if(!record)return 0;
        if(DoomXbandLevelObjectFlags(mode,U16(record))!=U16(record) && (record[0]&skill)) {
            want++;unsigned matches=0;
            for(unsigned object=Objects;object<Fixed;object+=Stride)
                if(!used[(object-Objects)/Stride] && Word(fx,object)!=65535 && superfx_ram_peek(fx,object+5)==type &&
                   Word(fx,object+8)==U16(record+2) && Word(fx,object+12)==U16(record+4)) {
                    used[(object-Objects)/Stride]=1;matches++;break;
                }
            for(unsigned object=Fixed;object<Fixed+FixedCount*8;object+=8)
                matches+=superfx_ram_peek(fx,object+5)==type && Word(fx,object+6)==p+2;
            if(matches>1)return 0;
            found+=matches;
        }
        p+=size;
    }
    return 0;
}
int DoomXbandLevelSector(const SuperFx *fx,int16_t x,int16_t y,unsigned *out) {
    if(!out || !DoomXbandEngineSupported(fx))return 0;
    unsigned count=Word(fx,0x9a),base=Word(fx,0x7c),node=Word(fx,0x80);
    unsigned bank=superfx_ram_peek(fx,0x7e),areas=Word(fx,0x82);
    if(!count || count>205 || node>=0x8000)return 0;
    for(unsigned n=0;n<4096;n++) {
        const uint8_t *p=Rom(fx,bank,(base+node)&65535,28);if(!p)return 0;
        int16_t dy=(int16_t)((uint16_t)y-U16(p)),dx=(int16_t)((uint16_t)x-U16(p+4));
        int32_t left=(int32_t)(int16_t)U16(p+2)*dy,right=(int32_t)(int16_t)U16(p+6)*dx;
        uint32_t side=(uint32_t)left-(uint32_t)right;
        node=U16(p+((side>>31)?26:16));
        if(node&0x8000) {
            const uint8_t *area=Rom(fx,bank,(areas+node)&65535,4);
            if(!area || area[3]>=count)return 0;
            *out=area[3];return 1;
        }
    }
    return 0;
}
static int Movable(unsigned p){return p>=Objects && p<Fixed && (p-Objects)%Stride==0;}
static int Linked(unsigned p) {
    return Movable(p) || (p>=Fixed && p<Fixed+FixedCount*8 && (p-Fixed)%8==0);
}
static int SetupBoundary(const SuperFx *fx) {
    /* _RLEnemiesBirth has finished all enemy/AI work before _RLPlayer.
     * No subsequent routine in this tick consumes its old processing list. */
    return !fx->ramcl && (!superfx_is_running(fx) || fx->pipeline_pc==0x8184);
}
int DoomXbandLevelDeathmatchKeys(SuperFx *fx,DoomXbandPlayerContext *fresh) {
    if(!fresh || !DoomXbandEngineSupported(fx) || !SetupBoundary(fx) ||
       !Movable(fresh->object) || Word(fx,0x18c)!=fresh->object || Word(fx,fresh->object)==65535 ||
       superfx_ram_peek(fx,fresh->object+5)!=0 || Word(fx,0x2c) || U16(fresh->player_weapon+2) ||
       Word(fx,0x1d2)!=100 || U16(fresh->hud+2)!=100 || Word(fx,fresh->object+32)!=100)return 0;
    /* xbpatches.a _XBRLI500: low byte = all keys, high byte = fist/pistol.
     * Preserve that existing arms byte instead of granting extra weapons. */
    Put(fx,0x1d8,Word(fx,0x1d8)|0xff);fresh->hud[8]=0xff;return 1;
}
int DoomXbandLevelEnablePlayerDrawing(SuperFx *fx) {
    static const uint8_t draw[]={0x3d,0xaf,0xd7,0x01,0xa0,0x18};
    if(!DoomXbandEngineSupported(fx) || !SetupBoundary(fx) ||
       memcmp(fx->rom+0x53da,draw,sizeof(draw)) ||
       (Word(fx,0x1ae) && Word(fx,0x1ae)!=0xd3de))return 0;
    Put(fx,0x1ae,0xd3de);return 1;
}
static int SectorLinks(const SuperFx *fx,unsigned sector) {
    unsigned p=Word(fx,Sectors+sector*SectorStride+12),previous=0;
    for(unsigned n=0;p && n<Count+FixedCount;n++) {
        if(!Linked(p) || Word(fx,p+2)!=previous || Word(fx,p)==65535 ||
           (Movable(p) && superfx_ram_peek(fx,p+22)!=sector))return 0;
        previous=p;p=Word(fx,p);
    }
    return p==0;
}
static unsigned ObjectIndex(unsigned p) {
    return Movable(p)?(p-Objects)/Stride:Count+(p-Fixed)/8;
}
static unsigned ObjectAddress(unsigned index) {
    return index<Count?Objects+index*Stride:Fixed+(index-Count)*8;
}
static int SectorMembership(const SuperFx *fx,uint8_t linked[Count+FixedCount]) {
    unsigned sectors=Word(fx,0x9a);
    if(!sectors || sectors>205)return 0;
    for(unsigned sector=0;sector<sectors;sector++) {
        if(!SectorLinks(fx,sector))return 0;
        for(unsigned p=Word(fx,Sectors+sector*SectorStride+12);p;p=Word(fx,p)) {
            unsigned index=ObjectIndex(p);
            if(linked[index])return 0;
            linked[index]=(uint8_t)(sector+1);
        }
    }
    return 1;
}

/* rlobjects.i: a dead soldier/sergeant keeps its movable object and gains
 * the item flag. Map items instead retain their fixed record after unlink. */
enum { Soldier=6,Sergeant=7,Shotgun=15,BFG=20,Invulnerable=43,Invisible=45,Goggles=48,ItemFlag=0x10 };
static int PickupType(unsigned object,unsigned type) {
    if(object<Fixed)return type==Soldier || type==Sergeant;
    return type>=Shotgun && type<=Goggles && type!=Invulnerable && type!=Invisible;
}
static int NativeDrop(const SuperFx *fx,unsigned p) {
    /* The native death animation removes Solid and Target and leaves the
     * corpse linked. A live enemy or a recycled slot must never be armed. */
    return Word(fx,p)!=65535 && !(superfx_ram_peek(fx,p+4)&0x28) && PickupType(p,superfx_ram_peek(fx,p+5));
}
static int WeaponStays(unsigned rules,unsigned type) {
    return (rules&DOOM_XBAND_WEAPONS_STAY) && (type==Sergeant || (type>=Shotgun && type<=BFG));
}
int DoomXbandPickupClaimed(const DoomXbandPickups *items,unsigned object,unsigned actor) {
    return items && actor<2 && Linked(object) && (items->slots[ObjectIndex(object)].claims&(1u<<actor));
}
int DoomXbandPickupTaken(const SuperFx *fx,DoomXbandPickups *items,unsigned rules,
                         unsigned object,unsigned actor,unsigned sector_head) {
    if(!Linked(object) || actor>1 || !(superfx_ram_peek(fx,object+4)&ItemFlag))return 0;
    unsigned type=superfx_ram_peek(fx,object+5);
    if(!PickupType(object,type))return 0;
    DoomXbandPickupSlot *slot=&items->slots[ObjectIndex(object)];
    if(WeaponStays(rules,type)) {
        slot->claims|=(uint8_t)(1u<<actor);
        return 1;
    }
    if(rules&DOOM_XBAND_RESPAWN_ITEMS) {
        if(object>=Fixed) {
            unsigned offset=sector_head-(Sectors+12);
            if(offset%SectorStride || offset/SectorStride>=Word(fx,0x9a) || offset/SectorStride>=205)return 0;
            slot->sector=(uint8_t)(offset/SectorStride);
        }
        slot->remaining=DOOM_XBAND_PICKUP_FIELDS;
    }
    return 0;
}
void DoomXbandPickupsNewLife(DoomXbandPickups *items,unsigned actor) {
    if(actor>1)return;
    for(unsigned i=0;i<Count+FixedCount;i++)items->slots[i].claims&=(uint8_t)~(1u<<actor);
}
int DoomXbandPickupsAdvance(SuperFx *fx,DoomXbandPickups *items,unsigned fields) {
    for(unsigned i=0;i<Count+FixedCount;i++) {
        DoomXbandPickupSlot *slot=&items->slots[i];
        if(!slot->remaining)continue;
        if(slot->remaining>fields){slot->remaining-=fields;continue;}
        unsigned p=ObjectAddress(i),sector=slot->sector;
        *slot=(DoomXbandPickupSlot){0};
        if(i<Count) {
            if(NativeDrop(fx,p))Put(fx,p+4,Word(fx,p+4)|ItemFlag);
            continue;
        }
        if(sector>=Word(fx,0x9a) || !SectorLinks(fx,sector))return 0;
        unsigned head=Sectors+sector*SectorStride+12,first=Word(fx,head);
        /* Its original neighbours can have moved, died or been taken too.
         * Rebuild both links against the current list, keeping the ROM position. */
        for(unsigned cur=first;cur;cur=Word(fx,cur))if(cur==p)return 0;
        Put(fx,p,first);Put(fx,p+2,0);
        if(first)Put(fx,first+2,p);
        Put(fx,head,p);
    }
    return 1;
}
int DoomXbandPickupsValid(const SuperFx *fx,const DoomXbandPickups *items,unsigned rules) {
    uint8_t linked[Count+FixedCount]={0};
    int checked=0;
    for(unsigned i=0;i<Count+FixedCount;i++) {
        const DoomXbandPickupSlot *slot=&items->slots[i];
        if(!slot->remaining && !slot->claims) {
            if(slot->sector)return 0;
            continue;
        }
        if(!checked && !SectorMembership(fx,linked))return 0;
        checked=1;
        unsigned p=ObjectAddress(i),type=superfx_ram_peek(fx,p+5),item=superfx_ram_peek(fx,p+4)&ItemFlag;
        if(!PickupType(p,type))return 0;
        if(i<Count) {
            if(!NativeDrop(fx,p))return 0;
        } else {
            const uint8_t *xy=Rom(fx,superfx_ram_peek(fx,0x98),Word(fx,p+6),4);
            unsigned sector;
            if(!xy || !DoomXbandLevelSector(fx,(int16_t)U16(xy),(int16_t)U16(xy+2),&sector) ||
               (slot->claims?linked[i]!=sector+1:slot->sector!=sector))return 0;
        }
        if(slot->claims) {
            if(!WeaponStays(rules,type) || slot->claims>3 || slot->remaining || slot->sector || !linked[i] || !item)return 0;
        } else {
            if(!(rules&DOOM_XBAND_RESPAWN_ITEMS) || WeaponStays(rules,type) || slot->remaining>DOOM_XBAND_PICKUP_FIELDS)return 0;
            if(i<Count) {
                if(!linked[i] || item || slot->sector)return 0;
            } else if(linked[i] || !item || slot->sector>=Word(fx,0x9a))return 0;
        }
    }
    return 1;
}
int DoomXbandLevelDeathmatch(SuperFx *fx,unsigned *out) {
    if(!DoomXbandEngineSupported(fx) || !SetupBoundary(fx))return 0;
    unsigned player=Word(fx,0x18c);
    if(!Movable(player) || Word(fx,player)==65535 ||
       superfx_ram_peek(fx,player+5)!=0 || Word(fx,0x2c))return 0;
    uint8_t linked[Count+FixedCount]={0},processed[Count]={0},remove[Count]={0};
    if(!SectorMembership(fx,linked))return 0;
    unsigned allocated=0,removing=0,processing=0,removing_processed=0;
    for(unsigned i=0;i<Count;i++) {
        unsigned p=Objects+i*Stride;
        if(Word(fx,p)==65535){if(linked[i])return 0;continue;}
        if(!linked[i])return 0;
        allocated++;
        unsigned type=superfx_ram_peek(fx,p+5);
        if(type>=6 && type<=14){remove[i]=1;removing++;}
        /* Only the existing player and monsters are expected before a fresh
         * deathmatch. Refuse a mid-game conversion with active projectiles. */
        else if(p!=player)return 0;
    }
    for(unsigned i=0;i<Count;i++) {
        unsigned entry=Word(fx,Processing+i*2);if(entry==65535)continue;
        unsigned p=entry+1;if(!Movable(p))return 0;
        unsigned index=(p-Objects)/Stride;
        if(processed[index] || !linked[index] || p==player)return 0;
        processed[index]=1;processing++;removing_processed+=remove[index];
    }
    if(allocated!=Word(fx,Allocated) || processing!=Word(fx,0x174))return 0;
    for(unsigned i=0;i<Count;i++)if(remove[i]) {
        unsigned p=Objects+i*Stride,previous=Word(fx,p+2),following=Word(fx,p);
        unsigned head=Sectors+superfx_ram_peek(fx,p+22)*SectorStride+12;
        Put(fx,previous?previous:head,following);if(following)Put(fx,following+2,previous);
        Put(fx,p,65535);Put(fx,p+2,0);
        Put(fx,p+4,(unsigned)superfx_ram_peek(fx,p+5)<<8|0x40);
    }
    for(unsigned i=0;i<Count;i++) {
        unsigned entry=Word(fx,Processing+i*2);
        if(entry!=65535 && remove[(entry+1-Objects)/Stride])Put(fx,Processing+i*2,65535);
    }
    Put(fx,Allocated,allocated-removing);Put(fx,0x174,processing-removing_processed);
    Put(fx,0xb2,0);Put(fx,0x4c,0); /* Level/player monster kill totals. */
    if(out)*out=removing;
    return 1;
}
static int Spawn(const SuperFx *fx,const DoomXbandStart *start,unsigned ignore,
                 unsigned *sector,int *floor,int *ceiling) {
    if(!DoomXbandLevelSector(fx,start->x,start->y,sector) || !SectorLinks(fx,*sector))return 0;
    unsigned data=Sectors+*sector*SectorStride;
    *floor=(int16_t)Word(fx,data+2);*ceiling=(int16_t)Word(fx,data+4);
    if(*ceiling-*floor<56)return 0;
    for(unsigned p=Objects;p<Fixed;p+=Stride) {
        if(p==ignore || Word(fx,p)==65535 || !(superfx_ram_peek(fx,p+4)&8))continue;
        int dx=(int16_t)Word(fx,p+8)-start->x,dy=(int16_t)Word(fx,p+12)-start->y;
        int z=(int16_t)Word(fx,p+14);
        if(dx>-40 && dx<40 && dy>-40 && dy<40 && z<*floor+56 && z+56>*floor)return 0;
    }
    return 1;
}
static void Body(const SuperFx *fx,unsigned source,const DoomXbandStart *start,
                 unsigned sector,int floor,int ceiling,uint8_t object[Stride]) {
    for(unsigned i=0;i<Stride;i++)object[i]=superfx_ram_peek(fx,source+i);
    W16(object,0);W16(object+2,0);object[4]=0xe8;object[5]=0;
    W16(object+6,0);W16(object+8,(uint16_t)start->x);
    W16(object+10,0);W16(object+12,(uint16_t)start->y);
    W16(object+14,(uint16_t)floor);W16(object+16,0);W16(object+18,0);
    W16(object+20,start->angle);object[22]=(uint8_t)sector;object[23]=15;
    memset(object+24,0,6);W16(object+32,100);W16(object+34,(uint16_t)floor);W16(object+36,(uint16_t)ceiling);
}
uint16_t DoomXbandLevelObjectFlags(unsigned mode,uint16_t flags) {
    if((mode==DOOM_XBAND_COOPERATIVE && (flags>>8)>=6) ||
       (mode==DOOM_XBAND_DEATHMATCH && (flags>>8)>=15))flags&=(uint16_t)~0x10u;
    return flags;
}
int DoomXbandLevelCoopNext(unsigned current,unsigned exit_code,unsigned *next) {
    /* rage.a NextLevelI; retail USA omits E1M6, E2M2/5/7 and E3M5. */
    static const uint8_t following[]={1,2,3,4,5,6,7,9,3,10,11,12,13,14,15,16,18,12,19,20,21,22,23,24,25,27,24};
    const uint32_t available=0x07bf5bdfu;
    if(!next || current>=27 || !(available&(1u<<current)) || exit_code>65535)return 0;
    exit_code&=255; /* Native type/tag word; RAGE consumes the type byte. */
    if(exit_code!=11 && exit_code!=51 && exit_code!=52)return 0;
    unsigned candidate;
    if(exit_code==51) {
        if(current==2)candidate=8;
        else if(current==11)candidate=17;
        else if(current==23)candidate=26;
        else return 0;
    } else candidate=following[current];
    while(candidate<27 && !(available&(1u<<candidate)))candidate=following[candidate];
    if(candidate>=27)return 2;
    *next=candidate;return 1;
}
int DoomXbandLevelPlacePlayer(SuperFx *fx,const DoomXbandStart *start,const DoomXbandPlayerContext *fresh) {
    if(!start || !fresh || !DoomXbandEngineSupported(fx) || !SetupBoundary(fx))return 0;
    DoomXbandPlayerContext live;
    if(!DoomXbandPlayerCapture(fx,&live) || memcmp(&live,fresh,sizeof(live)) ||
       !Movable(live.object) || Word(fx,live.object)==65535 || Word(fx,0x2c) ||
       Word(fx,live.object+32)!=100 || superfx_ram_peek(fx,live.object+5)!=0)return 0;
    unsigned object=live.object,old_sector=superfx_ram_peek(fx,object+22),sector;int floor,ceiling;
    if(old_sector>=Word(fx,0x9a) || !SectorLinks(fx,old_sector) ||
       !Spawn(fx,start,object,&sector,&floor,&ceiling))return 0;
    unsigned old_head=Sectors+old_sector*SectorStride+12,member=Word(fx,old_head);
    while(member && member!=object)member=Word(fx,member);
    if(member!=object)return 0;
    unsigned previous=Word(fx,object+2),following=Word(fx,object);
    uint8_t body[Stride];Body(fx,object,start,sector,floor,ceiling,body);
    /* Validate first; read the destination head after unlinking, since the
     * chosen start can belong to the original sector. */
    Put(fx,previous?previous:old_head,following);if(following)Put(fx,following+2,previous);
    unsigned new_head=Sectors+sector*SectorStride+12,head=Word(fx,new_head);W16(body,head);
    memcpy(fx->ram+object,body,sizeof(body));if(head)Put(fx,head+2,object);Put(fx,new_head,object);
    return 1;
}
int DoomXbandLevelAddPlayer(SuperFx *fx,const DoomXbandStart *start,DoomXbandPlayerContext *out) {
    if(!out || !start || !DoomXbandEngineSupported(fx) || !SetupBoundary(fx))return 0;
    DoomXbandPlayerContext player;
    if(!DoomXbandPlayerCapture(fx,&player) || Word(fx,player.object)==65535 ||
       superfx_ram_peek(fx,player.object+5)!=0 || Word(fx,0x2c) || Word(fx,player.object+32)!=100)return 0;
    unsigned sector;int floor,ceiling;
    if(!Spawn(fx,start,0,&sector,&floor,&ceiling))return 0;
    unsigned data=Sectors+sector*SectorStride,head=Word(fx,data+12);
    unsigned free_slot=0,allocated=0;
    for(unsigned p=Objects;p<Fixed;p+=Stride) {
        if(Word(fx,p)==65535){if(!free_slot)free_slot=p;continue;}
        allocated++;
    }
    if(!free_slot || allocated!=Word(fx,Allocated) || allocated>=Count)return 0;
    uint8_t object[Stride];Body(fx,player.object,start,sector,floor,ceiling,object);W16(object,head);
    /* All checks precede writes. Players have no native AI processing entry. */
    memcpy(fx->ram+free_slot,object,sizeof(object));
    Put(fx,data+12,free_slot);if(head)Put(fx,head+2,free_slot);
    Put(fx,Allocated,allocated+1);
    player.object=(uint16_t)free_slot;player.frags=0;
    memset(player.messages,0,sizeof(player.messages));memset(player.input,0,sizeof(player.input));
    *out=player;return 1;
}
int DoomXbandLevelAddCoopPlayer(SuperFx *fx,const DoomXbandLevel *level,DoomXbandPlayerContext *out) {
    if(!level || (level->player_mask&3)!=3)return 0;
    return DoomXbandLevelAddPlayer(fx,&level->players[1],out);
}
int DoomXbandLevelFreshCoopPlayer(SuperFx *fx,DoomXbandPlayerContext *out) {
    if(!out || !DoomXbandEngineSupported(fx) || !SetupBoundary(fx))return 0;
    unsigned object=Word(fx,0x18c);
    if(!Movable(object) || Word(fx,object)==65535 || superfx_ram_peek(fx,object+5)!=0 ||
       Word(fx,object+32)!=100 || Word(fx,0x2c))return 0;
    Put(fx,0x1d2,100);
    return DoomXbandPlayerCapture(fx,out);
}
int DoomXbandLevelCarryCoopInventory(SuperFx *fx,DoomXbandEngineState *next,const DoomXbandEngineState *previous) {
    uint8_t wire[DOOM_XBAND_ENGINE_WIRE_SIZE];
    if(!next || !previous || next->mode!=DOOM_XBAND_COOPERATIVE || previous->mode!=DOOM_XBAND_COOPERATIVE ||
       next->ticks || !DoomXbandEngineSupported(fx) || !SetupBoundary(fx) ||
       !DoomXbandEngineSave(next,wire,sizeof(wire)) || !DoomXbandEngineSave(previous,wire,sizeof(wire)) ||
       !DoomXbandEngineRoundEnded(previous))return 0;
    DoomXbandEngineState carried=*next;
    if(!DoomXbandEngineSwitch(fx,&carried,carried.active))return 0;
    for(unsigned actor=0;actor<2;actor++) {
        DoomXbandPlayerContext *to=&carried.players[actor];
        const DoomXbandPlayerContext *from=&previous->players[actor];
        if(!Movable(to->object) || Word(fx,to->object)==65535 || superfx_ram_peek(fx,to->object+5)!=0 ||
           Word(fx,to->object+32)!=100 || U16(to->hud+2)!=100 || U16(to->player_weapon+2))return 0;
        to->hud[8]=0; /* New-map keys never carry over. */
        if(U16(from->player_weapon+2))continue;
        unsigned health=U16(from->hud+2),weapon=U16(from->hud+12);
        if(!health || health>32767 || weapon>14 || (weapon&1) ||
           (weapon && !(from->hud[9]&(1u<<(weapon/2)))))return 0;
        memcpy(to->hud+2,from->hud+2,4); /* Health and armor. */
        to->hud[9]=from->hud[9];
        to->player_weapon[29]=from->player_weapon[29]; /* Backpack; not ComputerMap. */
        memcpy(to->player_weapon+52,from->player_weapon+52,8);
        W16(to->hud+20,weapon); /* Native first tick builds the selected weapon. */
    }
    /* All validation precedes authoritative writes. No old object references,
     * exit codes, damage flashes, powers or weapon-state pointers are copied. */
    for(unsigned actor=0;actor<2;actor++)Put(fx,carried.players[actor].object+32,U16(carried.players[actor].hud+2));
    if(!DoomXbandPlayerApply(fx,&carried.players[carried.active]))return 0;
    *next=carried;return 1;
}
int DoomXbandLevelRespawn(SuperFx *fx,DoomXbandEngineState *state,unsigned actor,
                         const DoomXbandStart *start,const DoomXbandPlayerContext *fresh) {
    uint8_t wire[DOOM_XBAND_ENGINE_WIRE_SIZE];
    if(!state || actor>1 || !start || !fresh || !DoomXbandEngineSupported(fx) ||
       !SetupBoundary(fx) || !DoomXbandEngineSave(state,wire,sizeof(wire)) ||
       U16(fresh->player_weapon+2) || U16(fresh->hud+2)!=100)return 0;
    DoomXbandEngineState next=*state;
    if(!DoomXbandEngineSwitch(fx,&next,next.active))return 0;
    DoomXbandPlayerContext *victim=&next.players[actor];unsigned object=victim->object;
    if(!(next.scored_dead&(1u<<actor)) || !U16(victim->player_weapon+2) || Word(fx,object+32)!=0 ||
       superfx_ram_peek(fx,object+5)!=0 || Word(fx,object)==65535)return 0;
    unsigned old_sector=superfx_ram_peek(fx,object+22),sector;int floor,ceiling;
    if(old_sector>=Word(fx,0x9a) || !SectorLinks(fx,old_sector) ||
       !Spawn(fx,start,object,&sector,&floor,&ceiling))return 0;
    unsigned previous=Word(fx,object+2),following=Word(fx,object);
    unsigned old_head=Sectors+old_sector*SectorStride+12;
    unsigned member=Word(fx,old_head);
    while(member && member!=object)member=Word(fx,member);
    if(member!=object)return 0;
    if(previous ? Word(fx,previous)!=object : Word(fx,old_head)!=object)return 0;
    uint8_t body[Stride];Body(fx,object,start,sector,floor,ceiling,body);
    DoomXbandPlayerContext restored=*fresh;restored.object=(uint16_t)object;restored.frags=victim->frags;
    if(next.mode==DOOM_XBAND_COOPERATIVE)
        restored.hud[8]=next.players[0].hud[8]|next.players[1].hud[8];
    memset(restored.messages,0,sizeof(restored.messages));memset(restored.input,0,sizeof(restored.input));
    *victim=restored;next.scored_dead&=~(1u<<actor);
    /* Remove first, then read destination head (it may be the same sector). */
    Put(fx,previous?previous:old_head,following);if(following)Put(fx,following+2,previous);
    unsigned new_head=Sectors+sector*SectorStride+12,head=Word(fx,new_head);W16(body,head);
    memcpy(fx->ram+object,body,sizeof(body));if(head)Put(fx,head+2,object);Put(fx,new_head,object);
    if(next.active==actor)DoomXbandPlayerApply(fx,victim);
    *state=next;return 1;
}

int DoomXbandLevelRespawnDeathmatch(SuperFx *fx,DoomXbandEngineState *state,unsigned actor,
                                   const DoomXbandLevel *level,const DoomXbandPlayerContext *fresh) {
    if(!state || actor>1 || state->mode!=DOOM_XBAND_DEATHMATCH || !level ||
       !level->deathmatch_count || level->deathmatch_count>DOOM_XBAND_MAX_STARTS)return 0;
    /* Reconstructible from the shared snapshot: save/restore and either
     * network role produce exactly the same permutation for this death. */
    uint32_t random=(uint32_t)state->ticks^(uint32_t)(state->ticks>>32)^UINT32_C(0x9e3779b9)*(actor+1);
    random^=(uint32_t)state->players[0].frags<<16;random^=state->players[1].frags;
    random^=random>>16;random*=UINT32_C(0x7feb352d);random^=random>>15;
    random*=UINT32_C(0x846ca68b);random^=random>>16;if(!random)random=1;
    unsigned order[DOOM_XBAND_MAX_STARTS];
    for(unsigned i=0;i<level->deathmatch_count;i++)order[i]=i;
    for(unsigned n=level->deathmatch_count;n>1;n--) {
        random^=random<<13;random^=random>>17;random^=random<<5;
        unsigned j=random%n,swap=order[n-1];order[n-1]=order[j];order[j]=swap;
    }
    for(unsigned i=0;i<level->deathmatch_count;i++)
        if(DoomXbandLevelRespawn(fx,state,actor,&level->deathmatch[order[i]],fresh))return 1;
    return 0;
}
