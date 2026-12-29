#pragma once
// US 01.00 JobWater and JobOil share a single SPU program. Each list
// contains 50 or 14 in-place records, the two pieces of a 64-job group.
// The program's only payload transfer back to main memory is a single
// 0x2DF0-byte PUT to the EA stored at 0x38, also the sole input record.
enum {TP_LIQUID_IMAGE=381876067, TP_LIQUID_EA=0x65ea80,
      TP_LIQUID_HEADER=0x03750008, TP_LIQUID_BYTES=0x2df0};
static int tp_liquid_independent(u32 base, u32 count, u32 dst, u32 chain) {
    if(count!=50 && count!=14)return 0;
    if((dst&15) || dst<0x10000000u || dst>=chain ||
       count*TP_LIQUID_BYTES>chain-dst || base<chain)return 0;
    for(u32 j=0;j<count;++j){
        const u32 p=base+256*j, addr=dst+j*TP_LIQUID_BYTES;
        if(vm_read64(p)!=TP_LIQUID_EA || vm_read32(p+8)!=TP_LIQUID_HEADER ||
           vm_read32(p+0xc) || vm_read32(p+0x10) ||
           vm_read32(p+0x14)!=TP_LIQUID_BYTES || vm_read32(p+0x18)!=TP_LIQUID_BYTES ||
           vm_read32(p+0x1c) || vm_read32(p+0x20) || vm_read32(p+0x24) ||
           vm_read32(p+0x28) || vm_read32(p+0x2c) ||
           vm_read32(p+0x30)!=TP_LIQUID_BYTES || vm_read32(p+0x34)!=addr ||
           vm_read64(p+0x38)!=addr || vm_read32(p+0x4c))return 0;
    }
    return 1;
}
