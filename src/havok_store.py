"""Prepare the scoped, fresh local-store Havok candidate and its isolated test.

The ordinary SPURS task ABI and all mailbox, channel and completion code
are copied verbatim except for supplying the just-initialized context and
removing the redundant copies. Never repoint ctx.ls to a separate buffer:
the runtime uses that distinction to recognize raw-SPU mailbox semantics.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def replace(s, old, new):
    if s.count(old) != 1:
        raise ValueError("Review changed ABI anchor " + old[:70])
    return s.replace(old, new)


def abi_header():
    header = (ROOT / "ps3recomp/runtime/spu/spu_lifted_job.h").read_text(encoding="utf-8")
    abi = header[header.index("static inline int32_t spu_run_lifted_job_abi("):
                 header.index("static inline int32_t spu_run_lifted_job_img(")]
    if sha256(abi.encode()).hexdigest()!="3c8b4aa0d68bebf02ee2519a3f03e45a37546068565509b4459de116e288ba75":
        raise ValueError("Review updated SPURS task ABI")
    abi = replace(abi, "spu_run_lifted_job_abi(", "tp_havok_loaded(")
    abi = replace(abi, "uint8_t* local_store,", "spu_context* prepared,")
    abi = replace(abi, "    spu_context ctx;\n    spu_context_init(&ctx, 0);", "#define ctx (*prepared)")
    abi = replace(abi, "    if (local_store) memcpy(ctx.ls, local_store, SPU_LS_SIZE);  /* job's LS in */", "")
    return replace(abi, "    if (local_store) memcpy(local_store, ctx.ls, SPU_LS_SIZE);  /* LS back out */",
                   "#undef ctx")


def variant(workload):
    start = workload.index("static void spu_async_run(")
    stop = workload.index("static DWORD WINAPI spu_async_thread(")
    original = workload[start:stop]
    if sha256(original.encode()).hexdigest()!="2faf424fcd54c0e55344738b9605ea64c14ffda757a5cb9279a0a8ccecd09581":
        raise ValueError("Review changed asynchronous task setup")
    body = replace(original, "    uint8_t* ls;", """    uint8_t* ls;
    spu_context *tp_fresh=NULL;""")
    body = replace(body, """    } else {
        ls = (uint8_t*)calloc(1, SPU_LS_SIZE);
    }""", """    } else {
        const int supported=!j->args_ea &&
            ((j->image_id==281619384 && j->image_size==145620) ||
             (j->image_id==298404646 && j->image_size==94108));
        const char *on=supported ? ps3_env_once("TP_HAVOK_STORE") : NULL;
        if(on && !strcmp(on,"1")){
            /* The same task gets a fresh stack context with the same
             * initial SPU state. Prepare its own store only once. */
            tp_fresh=(spu_context*)__builtin_alloca(sizeof(spu_context));
            spu_context_init(tp_fresh,0);
            ls=tp_fresh->ls;
            if(ps3_env_once("TP_GRID_BENCH")){
                static volatile LONG reported[2];
                if(!InterlockedCompareExchange(&reported[j->image_id==281619384],1,0))
                    fprintf(stderr,"[tp-havok-store] direct image=%d\\n",j->image_id);
            }
        } else ls = (uint8_t*)calloc(1, SPU_LS_SIZE);
    }""")
    body = replace(body, "            int32_t rc = spu_run_lifted_job_abi(j->fn, ls,",
                   """            int32_t rc = tp_fresh
                ? tp_havok_loaded(j->fn,tp_fresh,j->args_ea,j->image_id,
                                  1,j->have_r3 ? j->r3 : 0,0)
                : spu_run_lifted_job_abi(j->fn, ls,""")
    body = replace(body, "        if (!ts_slot) free(ls);", "        if (!ts_slot && !tp_fresh) free(ls);")
    return workload[:start]+abi_header()+"\n"+body+workload[stop:]


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    original = (ROOT / "build-probe/tp_workload.c").read_text(encoding="utf-8")
    prepared = variant(original)
    loader = original[original.index("static uint16_t rd_be16("):original.index("size_t spu_elf_image_size(")]
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/"test_havok_store.inc").write_text(abi_header()+loader,encoding="utf-8")
    (args.out/"havok_workload.c").write_text(prepared,encoding="utf-8")


if __name__=="__main__":
    main()
