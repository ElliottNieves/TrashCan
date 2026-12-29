# Test the same item class as the growth routine. A ball can catch fire
# before settling and acquiring its growth handle, so checking that handle
# alone leaves it vulnerable while falling into a burning pile.
set(dry_ball [=[
            const unsigned def=vm_read32(ctx->gpr[31]+0x164);
            const bool submerged=def && vm_read8(def+0x76) && tp_live_assist(4,0);
]=])
set(ignite "@@LOCAL(000,3749,13,0b5da86014cf04b3)@@")
tp_edit("${ignite}" "${ignite}
        {
${dry_ball}            if(submerged)goto loc_00012C9C;
        }")

# Keep existing flames active through oxygen loss, water and the second
# liquid check. Despawn, reset, destruction and invalid-material cleanup
# must still clear the fire. Never manufacture ignition or change damage.
foreach(resume IN ITEMS 0001CB30 0001D0B0)
    set(off "        @@LOCAL(000,8974,46,a96b18b777b903d1)@@\n        goto loc_${resume};")
    tp_edit("${off}" "        if(!tp_live_assist(3,0))\n    ${off}")
endforeach()
# When toggled on mid-fire, use the original submerged cooling path for
# the ball itself. Persistent fire still applies to everything around it.
set(not_wet "@@LOCAL(000,15567,44,37fe7ac5615815e9)@@")
tp_edit("        ${not_wet}" "        if(vm_read8(ctx->gpr[31]+0x6F2)){
${dry_ball}            if(!submerged){
                ${not_wet}
                if(tp_live_assist(3,0))goto loc_0001D0B0;
            }
        }else{
            ${not_wet}
        }")

# The original gates still require an active, non-burning ball with a
# valid growth handle. Use its own five-unit wet tick without draining a
# real pool or spawning a water splash if the tick is synthetic.
tp_edit("        @@LOCAL(000,15591,64,903eefdf99bff97e)@@" [=[        @@LOCAL(000,15591,64,903eefdf99bff97e)@@
        if(tp_live_assist(4,0))ctx->gpr[3]=1;]=])
tp_edit("        @@LOCAL(000,15604,64,221049a7c4b19f7e)@@" [=[        if(tp_live_assist(4,0)){
            ctx->gpr[3]=vm_read32(ctx->gpr[31]+0x6F8);
            ctx->gpr[4]=5;
            ctx->lr=0x0001D53C;func_00129080(ctx);DRAIN_TRAMPOLINE(ctx);
            @@LOCAL(000,15636,18,624956f649f44724)@@
        }
        @@LOCAL(000,15604,64,221049a7c4b19f7e)@@]=])

