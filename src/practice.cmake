# Keep PPU edits in build-tree copies. Normal and practice launches share
# unit 006's opt-in splash timing. Include before delivery.cmake so its
# forced PPU header applies to these units too.
function(tp_practice_unit index)
    set(original "${RECOMP_DIR}/ppu_recomp_${index}.cpp")
    set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_practice/ppu_recomp_${index}.cpp")
    get_target_property(units ${PORT_TARGET} SOURCES)
    list(FIND units "${original}" slot)
    if(slot EQUAL -1)
        message(FATAL_ERROR "Review practice source for PPU unit ${index}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" src)
    if(index STREQUAL "000")
        set(assist 1)
    else()
        set(assist 0)
    endif()
    string(CONFIGURE [=[
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" unsigned cellGcm_flip_request_count(void);
extern "C" int tp_live_assist(int,int);
static const bool tp_boot_practice = [] {
    auto on = [](const char *key) {
        const char *v = getenv(key);
        return v && strcmp(v, "1") == 0;
    };
    if (on("TP_INTERACTIVE")) {
        if (getenv("TP_GRID_BENCH") || getenv("TP_REPLAY_PAD")) return false;
        return on("TP_PLAY_PRACTICE") && on(@assist@ ? "TP_PLAY_BOSS" : "TP_PLAY_DROPS");
    }
    if (!on("TP_BENCH_PRACTICE") || !on("TP_REPLAY_PAD") ||
        !on("TP_GRID_BENCH") || getenv("TP_INTERACTIVE")) return false;
    fprintf(stderr, "[tp-practice] enabled unit=@index@\n");
    return true;
}();
#define tp_practice tp_live_assist(@assist@,tp_boot_practice)
]=] header @ONLY)

    if(index STREQUAL "000")
        # Re-enter the game's success sequence on the last countdown edge.
        # A fallen actor can already have lost its rigid body, so do not
        # fabricate a collision or pass a stale material to virtual calls.
        tp_edit("@@LOCAL(000,4919,38,49b329c3ce2df8f6)@@" [=[static void tp_damage(ppu_context* ctx,bool timeout);
@@LOCAL(000,4919,38,49b329c3ce2df8f6)@@]=])
        tp_edit("@@LOCAL(000,10244,38,b031cbef73c46617)@@" [=[@@LOCAL(000,10244,38,b031cbef73c46617)@@tp_damage(ctx,false);}
static void tp_damage(ppu_context* ctx,bool timeout) {]=])
        foreach(label IN ITEMS 00013D48 00013FBC)
            string(CONFIGURE [=[        @@LOCAL(000,3277,42,6addf8b6e09bd68e)@@
        @@LOCAL(000,4989,46,15c950f1a52f9f64)@@
loc_@label@:]=] decrement @ONLY)
            string(CONFIGURE [=[        if ((unsigned)ctx->gpr[4]==0u && tp_practice &&
            vm_read8(ctx->gpr[31]+0x132) && vm_read8(ctx->gpr[31]+0x133) &&
            vm_read32(ctx->gpr[31]+0x7D0)==0u) {
            fprintf(stderr,"[tp-practice] timeout clear flip=%u actor=%08x edge=@label@\n",
                cellGcm_flip_request_count(),(unsigned)ctx->gpr[31]);
            ctx->gpr[3]=(unsigned)ctx->gpr[31];
            tp_damage(ctx,true); DRAIN_TRAMPOLINE(ctx);
            @@LOCAL(000,5045,18,cec16e87357ca508)@@
        }
]=] rescue @ONLY)
            tp_edit("${decrement}" "${rescue}${decrement}")
        endforeach()
        # Enter only after the real PPU prologue. The timeout path reuses
        # the camera, audio, scoring, special Stage 6 rules and disarm code.
        set(entry [=[        @@LOCAL(000,10295,45,84689390b32b1aa0)@@
        @@LOCAL(000,4080,44,0dfb11fcc99a0a2a)@@]=])
        tp_edit("${entry}" [=[        @@LOCAL(000,10295,45,84689390b32b1aa0)@@
        if(timeout){
            ctx->gpr[24]=(unsigned)ctx->gpr[19];
            goto tp_boss_clear;
        }
        if(tp_live_assist(5,0)){
            // The exact same item-class test precedes Mottainai loss at
            // 18F30. Block the damage before any linked piece or FX updates.
            unsigned def=vm_read32(ctx->gpr[19]+0x164);
            if(def && vm_read8(def+0x74) && !vm_read8(ctx->gpr[19]+0x132))
                @@LOCAL(000,10386,18,59c19e640ef11c97)@@
        }
        @@LOCAL(000,4080,44,0dfb11fcc99a0a2a)@@]=])
        tp_edit([=[        @@LOCAL(000,10443,44,29ca795537d7cabf)@@
        @@LOCAL(000,412,36,902bedaf74ab5269)@@]=] [=[        @@LOCAL(000,10443,44,29ca795537d7cabf)@@
tp_boss_clear:
        @@LOCAL(000,412,36,902bedaf74ab5269)@@]=])
        tp_edit("@@LOCAL(000,10630,13,5c3a45625e73c67e)@@" [=[        if(timeout){
            // Same deferred break flag as 18D34. Never walk already
            // discarded Havok links or award a second clear.
            vm_write8(ctx->gpr[19]+0x734,1);
            @@LOCAL(000,10386,18,59c19e640ef11c97)@@
        }
@@LOCAL(000,10630,13,5c3a45625e73c67e)@@]=])
        include("${CMAKE_CURRENT_LIST_DIR}/practice_items.cmake")
        # A real landing can skip the physical damage call entirely. The
        # contact loop already resolved both bodies and materials here.
        # Only the falling side carries 6F1, from release until the first
        # contact is consumed. Its resolved damage target may be a parent.
        # Pass zero through the game's own virtual call, so the existing
        # material, health, Mottainai and linked-piece rules still apply.
        set(weak_landing [=[
            if(vm_read8(ctx->gpr[26]+0x6F1) && tp_live_assist(2,0) &&
               vm_read8(ctx->gpr[28]+0xD8) && !vm_read8(ctx->gpr[27]+0x734)){
                ctx->fpr[1]=0.0;
                goto tp_landing_hit;
            }
]=])
        set(no_resistance "@@LOCAL(000,12725,44,93d9d6b568ce7a5c)@@")
        set(no_damage "@@LOCAL(000,12752,47,c021b0e2da73bcfb)@@")
        tp_edit("${no_resistance}" "if(ctx->fpr[0]==0.0){\n${weak_landing}        }\n        ${no_resistance}")
        tp_edit("${no_damage}" "if(ctx->fpr[1]<=0.0 && ctx->fpr[1]>=-3.4028234663852886e38){\n${weak_landing}        }\n        ${no_damage}\ntp_landing_hit:")
        # func_000184D0 in the active boss damage path. Retain the game's
        # collision, linked-piece check, cleanup, scoring and effects.
        set(damage [=[        @@LOCAL(000,10346,44,a6e3ef5f1c5bb071)@@
        @@LOCAL(000,10347,65,e98647d7b07df8a7)@@]=])
        tp_edit("${damage}" [=[        @@LOCAL(000,10346,44,a6e3ef5f1c5bb071)@@
        @@LOCAL(000,10347,65,e98647d7b07df8a7)@@
        // Type zero is physical impact. At 185C0 the original code has
        // already tested the material's breakability and negative sentinel.
        if((unsigned)ctx->gpr[20]==0 && ctx->fpr[31]>=0.0 && ctx->fpr[0]>0.0 &&
           ctx->fpr[0]<=3.4028234663852886e38 && tp_live_assist(2,0))ctx->fpr[0]=0.0;
        if(tp_practice && (ctx->fpr[31]>0.0 || (ctx->fpr[31]==0.0 &&
           (vm_read64(ctx->gpr[1]+0x140)==0x18B50 || vm_read64(ctx->gpr[1]+0x140)==0x18CAC))) &&
           ctx->fpr[31]<=3.4028234663852886e38 &&
           ctx->fpr[0]>0.0 && ctx->fpr[0]<=3.4028234663852886e38 &&
           ctx->fpr[13]==0.0 && vm_read8(ctx->gpr[19]+0x132) && vm_read8(ctx->gpr[19]+0x133) &&
           vm_read32(ctx->gpr[19]+0x7D0)==0u){
            fprintf(stderr,"[tp-practice] hit flip=%u obj=%08x damage=%.6g remaining=%.6g\n",
                cellGcm_flip_request_count(),(unsigned)ctx->gpr[19],ctx->fpr[31],ctx->fpr[0]);
            // Zero overkill avoids applying extra damage to ordinary fragments.
            ctx->fpr[0]=0.0;
        }]=])
        tp_edit("        @@LOCAL(000,10565,41,7d2d9a637b81d89d)@@" [=[        if(tp_practice)fprintf(stderr,"[tp-practice] cleared flip=%u obj=%08x\n",
            cellGcm_flip_request_count(),(unsigned)ctx->gpr[19]);
        @@LOCAL(000,10565,41,7d2d9a637b81d89d)@@]=])
    else()
        # Only Mottainai actors are assigned to a helper at 12740. Both
        # helper routines check target Y twice, before reaching and again
        # after the normal delay. Relax only the 2.5 limit for finite Y.
        # Leave the actor position, assignment, timers and collection alone.
        foreach(site IN ITEMS 8268 84C0 8B68 8C80)
            if(site MATCHES "^8[24]")
                set(resume 7F28)
            else()
                set(resume 8644)
            endif()
            string(CONFIGURE [=[        ctx->lr = 0x000C@site@; ps3_indirect_call(ctx); DRAIN_TRAMPOLINE(ctx);
        @@LOCAL(000,417,44,a2b0409ea49c57a3)@@
        @@LOCAL(000,14084,106,6913d19843b22399)@@
        @@LOCAL(006,11131,108,dd720f39162fe88f)@@
        @@LOCAL(000,4168,178,1dee5ff90bd672ae)@@
        if ((!((ctx->cr >> 3) & 1))) goto loc_000C@resume@;]=] height_test @ONLY)
            string(REPLACE "if ((!((ctx->cr >> 3) & 1)))" [=[if (!(ctx->cr & 8u) && !(ctx->fpr[13]>=ctx->fpr[0] &&
            ctx->fpr[13]<=3.4028234663852886e38 && tp_live_assist(6,0)))]=] extended "${height_test}")
            tp_edit("${height_test}" "${extended}")
        endforeach()

        # func_000D8E78 advances through KIDOU entries at C4, then normally
        # counts ticks in C8 until the duration table wraps it back to zero.
        # Keep every entry callback (including the D6290 service calls),
        # apply invisible alpha and leave C8 zero for the next update.
        # 0 handles startup, 5..9 the agreement, 26..27 teardown/title audio.
        # Do not alter any of these or run extra guest updates.
        set(splash_entry [=[@@LOCAL(006,30685,13,87cdab7a1d3545d7)@@
        @@LOCAL(001,18909,44,782dac0ef372fe35)@@
        @@LOCAL(004,11236,44,e5927010ed6d578a)@@]=])
        set(splash_gate [=[
        {
            static const bool skip = [] {
                const char *flag = getenv("TP_SKIP_SPLASH");
                return flag && strcmp(flag, "1") == 0 && getenv("TP_INTERACTIVE") &&
                    !getenv("TP_REPLAY_PAD") && !getenv("TP_GRID_BENCH");
            }();
            if (skip) {
                const unsigned phase = vm_read32(ctx->gpr[3] + 0xC4);
                if ((phase >= 1 && phase <= 4) || (phase >= 10 && phase <= 25)) {
                    if (phase == 1 || phase == 10)
                        fprintf(stderr, "[tp-splash] skipping timed cards at phase %u\n", phase);
                    vm_write32(ctx->gpr[3] + 0xD4, 0);
                    ctx->fpr[1] = 0.0;
                    @@LOCAL(006,30689,64,b4260407e541bcb9)@@
                    @@LOCAL(006,31169,18,e08d5cd4a5254e2d)@@
                }
            }
        }
]=])
        tp_edit("${splash_entry}" "${splash_entry}\n${splash_gate}")
        # func_000C4248, slot zero in single-player only. Use the existing
        # no-op epilogue on the third drop, avoiding duplicate HUD updates.
        set(increment [=[@@LOCAL(006,6542,13,2ae72e1e1411c888)@@
        @@LOCAL(006,6543,54,b60c6b3425e7c417)@@
        @@LOCAL(000,7379,47,0b3cd0b29f8cf200)@@
        @@LOCAL(006,6545,48,1f85fb7ae6a230fc)@@
        @@LOCAL(000,508,41,176f43e187b5e5a7)@@
        @@LOCAL(000,4508,46,f0eac9921d9b612a)@@
        @@LOCAL(000,24830,43,9234147fc1a84e17)@@
        @@LOCAL(001,6863,44,731e7710b7243091)@@
        @@LOCAL(000,1600,41,b779f347e29b6055)@@
        @@LOCAL(006,6551,44,b2384f40d83d9703)@@
        @@LOCAL(000,4833,44,4e092ce03d0b801a)@@
        @@LOCAL(006,6553,41,fde24e9bb8274905)@@
        @@LOCAL(000,811,43,93e6548186c65fd4)@@]=])
        set(guard [=[        if (tp_practice && (unsigned)ctx->gpr[9] == 2u &&
            (unsigned)ctx->gpr[31] == 0u && (unsigned)ctx->gpr[29] == 0x951DB4u &&
            vm_read32(ctx->gpr[10] + 0xA4) == 0u) {
            fprintf(stderr, "[tp-practice] drop flip=%u scene=%08x player=0 count=2 lr=%08x\n",
                cellGcm_flip_request_count(), (unsigned)ctx->gpr[10] - 0x30B0u, (unsigned)ctx->lr);
            goto loc_000C4280;
        }
]=])
        string(REPLACE "        ctx->gpr[9] = ctx->gpr[9] +" "${guard}        ctx->gpr[9] = ctx->gpr[9] +" guarded "${increment}")
        tp_edit("${increment}" "${guarded}")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tp_practice")
    if(EXISTS "${local}")
        file(READ "${local}" previous)
    endif()
    if(NOT "${previous}" STREQUAL "${header}${src}")
        file(WRITE "${local}" "${header}${src}")
    endif()
    list(REMOVE_AT units ${slot})
    list(INSERT units ${slot} "${local}")
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units}")
    set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}" COMPILE_OPTIONS "-w")
endfunction()

tp_practice_unit(000)
tp_practice_unit(006)
