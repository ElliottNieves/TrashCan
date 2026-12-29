#pragma once

/* Return the midpoint's lead before an already scheduled endpoint. Only
 * share a positive tp_pose_recover adjustment across two display slots.
 * The caller keeps single ticks, slow poses and missed pairs separate.
 * A stage ID is only published for current, non-menu geometry poses.
 * Subtracting half the span from the endpoint rounds an odd midpoint
 * up by half a QPC tick without adding two absolute timestamps. */
static inline long long tp_recovery_lead(int enabled,int paired,
        unsigned stage,unsigned previous,long long recovery,
        long long span,long long hz){
    if(!enabled || !paired || !stage || stage!=previous || recovery<=0 ||
       hz<3000 || span<=hz/30 || span>=hz/24)return hz/60;
    return span/2;
}
