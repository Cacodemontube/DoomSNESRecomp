/* Boost dependency validation; include after magnet and boost code validators. */
static int PlayerBoostAttractionValid(const uint8_t*b,unsigned p){
    if(!PlayerBoostAbiValid(b,p))return 0;
    unsigned frame=Word16(b+p+4332);
    if(!frame)return 1;
    frame+=0x1e0000;
    if(!(frame+4608<=p-16||p+4608<=frame-16))return 0;
    return PickupMagnetPayloadAt(b,frame)==frame;
}
/* Include the reward validator before this file. Callback-bearing dispatchers
 * are accepted only against the already validated boost eligibility address. */
static int PlayerBoostLinksValid(const uint8_t*b,unsigned p){
    if(!PlayerBoostAttractionValid(b,p))return 0;
    unsigned reward=0;
    if(PickupRewardsValid(b)){reward=PickupRewardsPayload(b);if(!reward)return 1;}
    else{
        const uint8_t face[]={0xf4,0xb8,0xe8,0x3d,0xa0,0x20,0xe0,0x0a,0x30,1,0xa0,0x20,0x3d,0xa1,0xc6,0x51,0x40,3,3};
        if(memcmp(b+0x683b,face,sizeof(face)))return 0;
        reward=PickupRewardsPayloadAtCallback(b,p+4352);if(!reward)return 0;
    }
    if(!(reward+1536<=p-16||p+4608<=reward-16))return 0;
    unsigned frame=Word16(b+p+4332);
    if(frame){frame+=0x1e0000;if(!(reward+1536<=frame-16||frame+4608<=reward-16))return 0;}
    return 1;
}
static unsigned PlayerBoostPayload(const uint8_t*b){unsigned p=0x1e0000+Word16(b+0x1a3a);return PlayerBoostLinksValid(b,p)?p:0;}
static int EnginePickupsValid(const uint8_t*b){return PlayerBoostPayload(b)||(PickupMagnetValid(b)&&PickupRewardsValid(b));}
static unsigned EngineMagnetPayload(const uint8_t*b){unsigned p=PlayerBoostPayload(b);return p?(Word16(b+p+4332)?0x1e0000+Word16(b+p+4332):0):PickupMagnetPayload(b);}
static unsigned EngineRewardsPayload(const uint8_t*b){unsigned p=PlayerBoostPayload(b);return p?PickupRewardsPayloadAtCallback(b,p+4352):PickupRewardsPayload(b);}
