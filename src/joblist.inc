        /* NPUA80247 uses arrays of CellSpursJob descriptors for RSX holes.
         * Match single JOB dispatch. A subsequent SYNC sees the whole list done. */
        if (op == 6) {
            u32 list = (u32)(cmd & ~7ull);
            if (list < 0x10000 || list > 0x2ffffff0) {
                fprintf(stderr,"[joblist] invalid list %08X\n",list);
                jc_stop(slot,pc,ret_pc,1,cmd);
                return;
            }
            u32 n = vm_read32(list), stride = vm_read32(list+4);
            u64 base = vm_read64(list+8);
            if (n && (n > 65535 || (stride != 64 && stride != 128 && stride != 256) || base < 0x10000 ||
                    base > 0x30000000 || (base & 15) || base + (u64)n*stride > 0x30000000)) {
                fprintf(stderr,"[joblist] unsupported n=%u stride=%u desc=%u base=%llX\n",
                    n,stride,size_desc,(unsigned long long)base);
                jc_stop(slot,pc,ret_pc,1,cmd);
                return;
            }
            { extern u32 g_spurs_job_ls_handle; InterlockedExchange((volatile LONG*)&g_spurs_job_ls_handle,(LONG)jc_ea); }
            int parallel = n && tp_grid(jc_ea,(u32)base,n,stride);
            if (parallel) jobs+=n;
            else for (u32 j=0; j<n; ++j)
                jc_run_one_job((u32)base+j*stride,jobs++,stride);
            tp_water_signal((u32)base,n,stride);
            if (n) idle=0;
            pc+=8; idle_pc=pc; continue;
        }




