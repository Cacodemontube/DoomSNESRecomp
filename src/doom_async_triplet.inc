/* Experimental complete-world pipeline. Compile with DOOM_TRIPLET_RESEARCH,
 * then opt in locally with DOOM_ASYNC_TRIPLET=1. Replay probes enable the
 * research implementation independently; distributable builds exclude it. */
#if !defined(DOOM_RENDERER_SYNCHRONOUS) && (defined(DOOM_TRIPLET_RESEARCH) || defined(DOOM_REPLAY_PARALLEL))
#include "desktop/host_clock.h"
typedef struct TripletWorker {
    SDL_Thread *thread;
    DoomSemaphore *request,*done;
    AsyncStopFlag shutdown;
    RenderJob job;
    uint8_t *work;
    AsyncPicture *output;
    bool completed;
    unsigned delay_ms;
#ifdef DOOM_REPLAY_PARALLEL
    DoomSemaphore *test_gate;
#endif
} TripletWorker;
#ifdef DOOM_REPLAY_PARALLEL
static int triplet_test_fail_worker=-1;
#endif
static struct {
    TripletWorker workers[3];
    uint8_t *rom,*ram,*previous,*oracle_work;
    AsyncPicture *oracle;
    unsigned ram_size,rom_size,generation,published_generation;
    uint64_t epoch,job_epoch,key,published_key;
    Camera published_camera,desired_camera;
    double started,published_request,latency_estimate,last_fraction;
    double job_lead_ms,published_lead_ms;
    bool ready,busy,have_picture,unavailable,verify;
} triplet_renderer;
static bool triplet_disabled;
static double triplet_retry_at;

static double TripletNow(void)
{
    return (double)SDL_GetPerformanceCounter()/SDL_GetPerformanceFrequency();
}
static bool TripletRequested(void)
{
    const char *enabled=getenv("DOOM_ASYNC_TRIPLET");
    return enabled && !strcmp(enabled,"1") && !triplet_disabled &&
        (!triplet_retry_at || TripletNow()>=triplet_retry_at);
}
static bool TripletBusy(void) { return triplet_renderer.busy; }
static void InvalidateTripletPicture(void)
{
    triplet_renderer.epoch++;
    triplet_renderer.have_picture=false;
}
static int TripletWorkerMain(void *opaque)
{
    TripletWorker *worker=opaque;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_NORMAL);
    for(;;) {
        DoomWaitSemaphore(worker->request);
        if(AsyncGetStop(&worker->shutdown))return 0;
#ifdef DOOM_REPLAY_PARALLEL
        if(worker->test_gate)DoomWaitSemaphore(worker->test_gate);
        if(AsyncGetStop(&worker->shutdown))return 0;
#endif
        for(unsigned ms=0;ms<worker->delay_ms;ms++) {
            SDL_Delay(1);
            if(AsyncGetStop(&worker->shutdown))return 0;
        }
        ExecuteRenderJob(&worker->job);
        DoomSignalSemaphore(worker->done);
    }
}
static void StopTripletRenderer(void)
{
    for(unsigned i=0;i<3;i++) {
        TripletWorker *worker=&triplet_renderer.workers[i];
        if(worker->thread) {
            AsyncSetStop(&worker->shutdown,1);
            DoomSignalSemaphore(worker->request);
#ifdef DOOM_REPLAY_PARALLEL
            if(worker->test_gate)DoomSignalSemaphore(worker->test_gate);
#endif
        }
    }
    for(unsigned i=0;i<3;i++) {
        TripletWorker *worker=&triplet_renderer.workers[i];
        if(worker->thread)SDL_WaitThread(worker->thread,NULL);
        if(triplet_renderer.busy && worker->thread &&
           (worker->completed || DoomTryWaitSemaphore(worker->done)))MergeRenderJob(&worker->job);
        if(worker->request)SDL_DestroySemaphore(worker->request);
        if(worker->done)SDL_DestroySemaphore(worker->done);
        free(worker->work);free(worker->output);
    }
    if(triplet_renderer.busy)s.stats.async_cancelled++;
    free(triplet_renderer.rom);free(triplet_renderer.ram);free(triplet_renderer.previous);
    free(triplet_renderer.oracle);free(triplet_renderer.oracle_work);
    memset(&triplet_renderer,0,sizeof(triplet_renderer));
}
static bool EnsureTripletRenderer(void)
{
    if(triplet_renderer.ready)return true;
    if(triplet_renderer.unavailable)return false;
    if(triplet_retry_at && TripletNow()>=triplet_retry_at) {
        triplet_retry_at=0;s.stats.async_retries++;
    }
    triplet_renderer.ram_size=s.snapshot.ram_size;
    triplet_renderer.rom_size=s.snapshot.rom_size;
    triplet_renderer.rom=malloc(triplet_renderer.rom_size);
    triplet_renderer.ram=malloc(triplet_renderer.ram_size);
    triplet_renderer.previous=malloc(triplet_renderer.ram_size);
    const char *verify=getenv("DOOM_TRIPLET_VERIFY");
    triplet_renderer.verify=verify && !strcmp(verify,"1");
    if(triplet_renderer.verify) {
        triplet_renderer.oracle=calloc(1,sizeof(AsyncPicture));
        triplet_renderer.oracle_work=malloc(triplet_renderer.ram_size);
    }
    if(!triplet_renderer.rom || !triplet_renderer.ram || !triplet_renderer.previous ||
       (triplet_renderer.verify && (!triplet_renderer.oracle || !triplet_renderer.oracle_work)))goto failed;
    for(unsigned i=0;i<3;i++) {
#ifdef DOOM_REPLAY_PARALLEL
        if((int)i==triplet_test_fail_worker)goto failed;
#endif
        TripletWorker *worker=&triplet_renderer.workers[i];
        worker->work=malloc(triplet_renderer.ram_size);
        worker->output=calloc(1,sizeof(AsyncPicture));
        worker->request=SDL_CreateSemaphore(0);worker->done=SDL_CreateSemaphore(0);
        if(!worker->work || !worker->output || !worker->request || !worker->done)goto failed;
        worker->thread=SDL_CreateThread(TripletWorkerMain,"doom-world-view",worker);
        if(!worker->thread)goto failed;
    }
    triplet_renderer.ready=true;
    return true;
failed:
    StopTripletRenderer();triplet_renderer.unavailable=true;s.stats.async_fallbacks++;
    return false;
}
static bool TripletScenesEqual(const DoomResolutionScene *a,const DoomResolutionScene *b)
{
    return a->count==b->count && a->sprite_count==b->sprite_count &&
        a->view_z==b->view_z && a->light_adjust==b->light_adjust &&
        a->invulnerable==b->invulnerable && a->sky2==b->sky2 &&
        a->continuous_uv==b->continuous_uv && a->ray_limit==b->ray_limit &&
        a->horizon_offset==b->horizon_offset &&
        !memcmp(a->sectors,b->sectors,sizeof(a->sectors)) &&
        !memcmp(a->segments,b->segments,a->count*sizeof(*a->segments)) &&
        !memcmp(a->sprites,b->sprites,a->sprite_count*sizeof(*a->sprites));
}
static bool VerifyTripletWorker(unsigned view)
{
    TripletWorker *worker=&triplet_renderer.workers[view];
    if(!triplet_renderer.verify)return true;
    AsyncPicture *oracle=triplet_renderer.oracle;
    memset(oracle,0,sizeof(*oracle));
    RenderJob expected=worker->job;
    expected.instructions=0;expected.third=0;expected.success=false;
    BindAsyncOutputs(&expected,oracle,triplet_renderer.oracle_work);
    if(view)expected.messages=expected.message_buffer=NULL;
    ExecuteRenderJob(&expected);
    const AsyncPicture *actual=worker->output;
    bool equal=expected.success==worker->job.success &&
        expected.instructions==worker->job.instructions &&
        !memcmp(triplet_renderer.oracle_work,worker->work,triplet_renderer.ram_size) &&
        !memcmp(actual->pixels,oracle->pixels,sizeof(actual->pixels)) &&
        !memcmp(actual->floors,oracle->floors,sizeof(actual->floors)) &&
        !memcmp(actual->objects,oracle->objects,sizeof(actual->objects)) &&
        !memcmp(actual->messages,oracle->messages,sizeof(actual->messages)) &&
        !memcmp(actual->floor_used,oracle->floor_used,sizeof(actual->floor_used)) &&
        TripletScenesEqual(&actual->scene,&oracle->scene);
    if(equal)s.stats.async_verified++;
    else {
        s.stats.async_mismatches++;triplet_disabled=true;
        fprintf(stderr,"[doom-triplet-mismatch] view=%u success=%d/%d instructions=%llu/%llu ram=%d pixels=%d floors=%d objects=%d messages=%d scene=%d\n",
            view,worker->job.success,expected.success,
            (unsigned long long)worker->job.instructions,(unsigned long long)expected.instructions,
            !memcmp(triplet_renderer.oracle_work,worker->work,triplet_renderer.ram_size),
            !memcmp(actual->pixels,oracle->pixels,sizeof(actual->pixels)),
            !memcmp(actual->floors,oracle->floors,sizeof(actual->floors)),
            !memcmp(actual->objects,oracle->objects,sizeof(actual->objects)),
            !memcmp(actual->messages,oracle->messages,sizeof(actual->messages)),
            TripletScenesEqual(&actual->scene,&oracle->scene));
        fprintf(stderr,"[doom-triplet-scene] count=%u/%u sprites=%u/%u sectors=%d segments=%d sprites_equal=%d z=%d/%d light=%u/%u\n",
            actual->scene.count,oracle->scene.count,actual->scene.sprite_count,oracle->scene.sprite_count,
            !memcmp(actual->scene.sectors,oracle->scene.sectors,sizeof(actual->scene.sectors)),
            actual->scene.count==oracle->scene.count && !memcmp(actual->scene.segments,oracle->scene.segments,oracle->scene.count*sizeof(*oracle->scene.segments)),
            actual->scene.sprite_count==oracle->scene.sprite_count && !memcmp(actual->scene.sprites,oracle->scene.sprites,oracle->scene.sprite_count*sizeof(*oracle->scene.sprites)),
            actual->scene.view_z,oracle->scene.view_z,actual->scene.light_adjust,oracle->scene.light_adjust);
        if(actual->scene.count==oracle->scene.count) {
            const uint8_t *a=(const uint8_t *)actual->scene.segments,*b=(const uint8_t *)oracle->scene.segments;
            for(size_t n=0;n<oracle->scene.count*sizeof(*oracle->scene.segments);n++)if(a[n]!=b[n]) {
                fprintf(stderr,"[doom-triplet-segment] item=%u byte=%u actual=%u expected=%u\n",
                    (unsigned)(n/sizeof(DoomResolutionSegment)),(unsigned)(n%sizeof(DoomResolutionSegment)),a[n],b[n]);break;
            }
        }
    }
    return equal;
}
static void SubmitTriplet(Camera camera,double fraction,uint64_t key)
{
    triplet_renderer.started=TripletNow();
    RenderInputs inputs=CurrentRenderInputs();
    memcpy(triplet_renderer.rom,inputs.snapshot.rom,triplet_renderer.rom_size);
    memcpy(triplet_renderer.ram,inputs.ram,triplet_renderer.ram_size);
    memcpy(triplet_renderer.previous,inputs.previous_ram,triplet_renderer.ram_size);
    inputs.snapshot.rom=triplet_renderer.rom;
    inputs.ram=inputs.snapshot.ram=triplet_renderer.ram;
    inputs.previous_ram=triplet_renderer.previous;
    inputs.native_sprites=true;inputs.widescreen=true;
    const int yaws[]={0,-0x2000,0x2000};
    for(unsigned i=0;i<3;i++) {
        TripletWorker *worker=&triplet_renderer.workers[i];
        memset(&worker->job,0,sizeof(worker->job));worker->completed=false;
        /* Sprite records are sorted/reused by native BUILD. Optional map
         * and rotation fields must not inherit another object's old slot. */
        memset(worker->output->scene.sprites,0,sizeof(worker->output->scene.sprites));
        worker->job.inputs=inputs;worker->job.camera=camera;
        worker->job.fraction=fraction;worker->job.yaw=yaws[i];
        BindAsyncOutputs(&worker->job,worker->output,worker->work);
        if(i)worker->job.messages=worker->job.message_buffer=NULL;
    }
    triplet_renderer.generation=s.generation;triplet_renderer.key=key;
    triplet_renderer.last_fraction=fraction;
    triplet_renderer.job_epoch=triplet_renderer.epoch;
    triplet_renderer.busy=true;
    s.stats.async_submitted++;
    for(unsigned i=0;i<3;i++)DoomSignalSemaphore(triplet_renderer.workers[i].request);
}
static void SeedTriplet(Camera camera,uint64_t key)
{
    if(!triplet_renderer.ready || triplet_renderer.have_picture)return;
    triplet_renderer.have_picture=true;
    triplet_renderer.published_camera=camera;triplet_renderer.published_key=key;
    triplet_renderer.published_generation=s.generation;
    triplet_renderer.published_request=TripletNow();
    triplet_renderer.published_lead_ms=0;
}
static bool RenderTriplet(Camera camera,double fraction,uint64_t key)
{
    triplet_renderer.desired_camera=camera;
    if(!EnsureTripletRenderer())return false;
    if(triplet_renderer.busy) {
        bool complete=true;
        for(unsigned i=0;i<3;i++) {
            TripletWorker *worker=&triplet_renderer.workers[i];
            if(!worker->completed)worker->completed=DoomTryWaitSemaphore(worker->done);
            complete &= worker->completed;
        }
        if(complete) {
            triplet_renderer.busy=false;
            bool success=true;
            for(unsigned i=0;i<3;i++) {
                MergeRenderJob(&triplet_renderer.workers[i].job);
                success &= triplet_renderer.workers[i].job.success && VerifyTripletWorker(i);
            }
            if(!success) {
                s.stats.async_fallbacks++;triplet_disabled=true;
                triplet_renderer.have_picture=false;
                return false;
            }
            double age=TripletNow()-triplet_renderer.started;
            if(triplet_renderer.job_epoch==triplet_renderer.epoch &&
               s.generation-triplet_renderer.generation<=1 && age<=0.100 &&
               (!triplet_renderer.have_picture || triplet_renderer.generation>=triplet_renderer.published_generation)) {
                for(unsigned i=0;i<3;i++) {
                    const AsyncPicture *picture=triplet_renderer.workers[i].output;
                    memcpy(s.pictures[i],picture->pixels,sizeof(picture->pixels));
                    memcpy(s.floors[i],picture->floors,sizeof(picture->floors));
                    memcpy(s.object_pixels[i],picture->objects,sizeof(picture->objects));
                    memcpy(s.floor_used[i],picture->floor_used,sizeof(picture->floor_used));
                    s.resolution_scenes[i]=picture->scene;
                }
                memcpy(s.work_ram,triplet_renderer.workers[0].work,triplet_renderer.ram_size);
                memcpy(s.presented_ram,s.work_ram,triplet_renderer.ram_size);
                memcpy(s.message_pixels,triplet_renderer.workers[0].output->messages,sizeof(s.message_pixels));
                for(unsigned view=0;view<3;view++)for(unsigned i=0;i<s.resolution_scenes[view].sprite_count;i++)
                    DoomResolutionRotateSprite(&s.resolution_scenes[view].sprites[i],s.work_ram,
                        triplet_renderer.ram_size,triplet_renderer.rom,triplet_renderer.rom_size);
                s.resolution_cache_valid=s.geometry_ready=false;
                triplet_renderer.published_camera=triplet_renderer.workers[0].job.camera;
                triplet_renderer.published_key=triplet_renderer.key;
                triplet_renderer.published_generation=triplet_renderer.generation;
                triplet_renderer.published_request=triplet_renderer.started;
                triplet_renderer.published_lead_ms=triplet_renderer.job_lead_ms;
                double observed=fmin(0.025,age);
                triplet_renderer.latency_estimate=triplet_renderer.latency_estimate>0
                    ? 0.75*triplet_renderer.latency_estimate+0.25*observed : observed;
                triplet_renderer.have_picture=true;s.stats.async_accepted++;
            } else s.stats.async_stale++;
        } else if(TripletNow()-triplet_renderer.started>0.100) {
            /* Test delays can be cancelled promptly; real jobs retain their
             * existing finite instruction guard. Never publish late output. */
            StopTripletRenderer();triplet_retry_at=TripletNow()+2;
            s.stats.async_fallbacks++;s.stats.async_temporary_fallbacks++;
            return false;
        }
    }
    if(!triplet_renderer.have_picture)return false; /* synchronous warmup */
    if(TripletNow()-triplet_renderer.published_request>0.150) {
        StopTripletRenderer();triplet_retry_at=TripletNow()+2;
        s.stats.async_fallbacks++;s.stats.async_temporary_fallbacks++;
        return false;
    }
    s.cached=true;s.cached_resolution_scene=true;
    s.cached_camera=triplet_renderer.published_camera;
    s.cached_scene_key=triplet_renderer.published_key;
    s.cached_generation=triplet_renderer.published_generation;
    double lead_ms=0;
    const char *lead=getenv("DOOM_TRIPLET_LEAD");
    if(lead && !strcmp(lead,"1") && s.has_previous && s.interval) {
        double base=fraction;
        fraction=fmin(1,fraction+triplet_renderer.latency_estimate*SNES_HOST_NTSC_HZ/s.interval);
        if(triplet_renderer.generation==s.generation)fraction=fmax(fraction,triplet_renderer.last_fraction);
        camera=s.current;
        if(fraction<1) {
            camera.x=InterpolateCoordinate(s.previous.x,s.current.x,fraction);
            camera.y=InterpolateCoordinate(s.previous.y,s.current.y,fraction);
            camera.z=InterpolateCoordinate(s.previous.z,s.current.z,fraction);
            camera.angle=DoomInterpolateAngle(s.previous.angle,s.current.angle,fraction);
        }
        camera.angle &= 0xffc0;
        key=SceneKey(fraction);
        lead_ms=1000*fmax(0,fraction-base)*s.interval/SNES_HOST_NTSC_HZ;
    }
    if(!triplet_renderer.busy &&
       (s.generation!=triplet_renderer.published_generation ||
        memcmp(&camera,&triplet_renderer.published_camera,sizeof(camera)) || key!=triplet_renderer.published_key))
    {
        triplet_renderer.job_lead_ms=lead_ms;
        SubmitTriplet(camera,fraction,key);
    }
    s.stats.async_reused++;
    return true;
}
#else
static void StopTripletRenderer(void) {}
static void InvalidateTripletPicture(void) {}
#ifndef DOOM_RENDERER_SYNCHRONOUS
static bool TripletRequested(void) { return false; }
static bool TripletBusy(void) { return false; }
static bool RenderTriplet(Camera camera,double fraction,uint64_t key) {
    (void)camera;(void)fraction;(void)key;return false;
}
static void SeedTriplet(Camera camera,uint64_t key) { (void)camera;(void)key; }
#endif
#endif
