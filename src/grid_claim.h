#pragma once
// Slots only advance during one pinned list. The last worker has already
// claimed the final row when next reaches count. Other helpers can leave
// without a further locked write. A stale smaller value still goes through
// the atomic claim and the caller's bounds check. Joining is unchanged.
static inline LONG tp_grid_claim(volatile LONG *next,LONG count){
    if(__atomic_load_n(next,__ATOMIC_RELAXED)>=count)return count;
    return InterlockedIncrement(next)-1;
}
