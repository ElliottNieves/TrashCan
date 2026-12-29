/* Report exactly the emitter's values. R18 addresses the normalized
 * direction at 0x2BF04. The emitters update remaining volume at +118. */
{
    static const unsigned observe = []() {
        const char *stage=getenv("TP_DIAGNOSTIC_STAGE"), *flag=getenv("TP_TOILET_CHECK");
        if(!stage || strcmp(stage,"3"))return 0u;
        if(tp_practice && flag && !strcmp(flag,"1") && getenv("TP_POOL_CHECK"))return 1u;
        auto on=[](const char *name) {
            const char *v=getenv(name);
            return v && !strcmp(v,"1");
        };
        return on("TP_WATER_NATURAL") && on("TP_GRID_BENCH") && on("TP_REPLAY_PAD") &&
               !getenv("TP_POOL_CHECK") && !getenv("TP_INTERACTIVE") ? 2u : 0u;
    }();
    // For the long natural queue test log only actual calls to the two
    // emitters. Per-update volume and tilt probes are for isolated picks.
    if(observe==1 || (observe==2 && tp_event>=2)) {
        unsigned actor=(unsigned)ctx->gpr[30], request=cellGcm_flip_request_count();
        if(actor && request>=1300 && request<=(observe==2?11940u:3200u)) {
            auto value=[&](unsigned addr) {
                uint32_t u=vm_read32(addr);
                float v;
                memcpy(&v,&u,4);
                return v;
            };
            unsigned pool=vm_read32(0x910c80);
            unsigned tilt=tp_event==0?0u:(unsigned)ctx->gpr[18];
            fprintf(stderr,"[%s] request=%u actor=%08x id=%08x state=%u event=%s "
                "capacity=%.9g remaining=%.9g tilt=%.6g,%.6g,%.6g level=%.9g\n",
                observe==2?"tp-water-pour":"tp-toilet",
                request,actor,(unsigned)vm_read32(actor+0x104),(unsigned)vm_read32(actor+0x120),
                tp_event==0?"update":tp_event==1?"tilt":tp_event==2?"pourA":"pourB",
                value(actor+0x114),value(actor+0x118),tilt?value(tilt):0.f,
                tilt?value(tilt+4):0.f,tilt?value(tilt+8):0.f,pool?value(pool+0xbc):0.f);
        }
    }
}
