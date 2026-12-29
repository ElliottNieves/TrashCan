#pragma once
#include <string.h>
#include <stdint.h>

/* Descriptor tables are immutable until the renderer fence recycles the
 * ring. An update to ANY source view invalidates all hits in both banks.
 * No reliance on texture addresses, hashes or unchanged guest data. */
typedef struct {
    uint64_t epoch,handle;
    uint32_t slots[16];
} tp_table_entry;
static tp_table_entry tp_srv_cache[256];
static uint64_t tp_srv_epoch=1,tp_table_hits,tp_table_misses;
static int tp_table_enabled;
static void tp_invalidate_tables(void){
    if(++tp_srv_epoch==0){
        memset(tp_srv_cache,0,sizeof(tp_srv_cache));
        tp_srv_epoch=1;
    }
}
static tp_table_entry *tp_select_table(const uint32_t *slots) {
    return tp_srv_cache+((slots[0]*37u + slots[1]*11u + slots[2]*3u + slots[3]) & 255u);
}
static uint64_t tp_lookup_table(const uint32_t *slots){
    const tp_table_entry *entry=tp_select_table(slots);
    if(entry->epoch!=tp_srv_epoch || memcmp(slots,entry->slots,sizeof(entry->slots)))return 0;
    ++tp_table_hits;
    return entry->handle;
}
static void tp_save_table(const uint32_t *slots,uint64_t handle){
    tp_table_entry *entry=tp_select_table(slots);
    entry->epoch=tp_srv_epoch;
    memcpy(entry->slots,slots,sizeof(entry->slots));
    entry->handle=handle;
    ++tp_table_misses;
}
