"""Assemble and run the upstream MFC lifetime fixtures with native Windows APIs.

Only the harness's pthread and mmap calls are adapted. A private copy of the
current tp_channels.c registry block and its normal tp_dma.h implement the
lookups and list transfers. Test support for unrelated runtime callbacks
is in test_mfc_lifetime.h. Run via probe/test_mfc_lifetime.ps1.
"""
from argparse import ArgumentParser
from hashlib import sha256
import os
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / ".local/mfc-lifetime"
BUILD = ROOT / "build-probe"
TESTS = ROOT / "ps3recomp/runtime/spu/tests"


def checked(text, name, expected):
    digest = sha256(text.encode()).hexdigest()
    if digest != expected:
        raise ValueError(f"Review changed {name} before testing ({digest})")
    return text


def prepare():
    source = (BUILD/"tp_channels.c").read_text(encoding="utf-8")
    begin = source.index("typedef struct spu_mfc_slot")
    end = source.index("/* ===", source.index("void spu_mfc_forget_range", begin))
    registry = checked(source[begin:end], "MFC registry",
                       "ae9d48eae0131edfb2bb6ce1b571157323e2728bc3344cd977f322baf9ac62a5")
    slots = checked((TESTS/"test_spu_mfc_slots.c").read_text(), "slot tests",
                    "cf593b75a1f8d25d65ca73004f20738b3538f320fbfea3f13d0df0dacd077c54")
    lookup = checked((TESTS/"test_spu_mfc_lookup_cache.c").read_text(), "cache tests",
                     "0536b875802be34b18746f159c20beaba04f5cc93aa445d04a6f5d4d7327fd24")
    test = lookup[lookup.index("static SRWLOCK* cache_fixture_lock;"):]
    slots = slots[slots.index("/* Guest memory."):]
    test = test.replace('#include "test_spu_mfc_slots.c"', slots)
    changes = (
        ('#include "../spu_channels.c"', '#include "test_mfc_lifetime.h"'),
        ('#include "../spu_lifted_job.h"', '#include "spu_lifted_job.h"'),
        ("static void* claim_thread", "static DWORD WINAPI claim_thread"),
        ("static void* cache_worker", "static DWORD WINAPI cache_worker"),
        ("return NULL;", "return 0;"),
        ("pthread_t ", "HANDLE "),
        ("pthread_create(&th[w], NULL, claim_thread, (void*)(intptr_t)w) != 0",
         "!(th[w] = CreateThread(NULL, 0, claim_thread, (void*)(intptr_t)w, 0, NULL))"),
        ("pthread_create(&thread, NULL, cache_worker, request) == 0",
         "(thread = CreateThread(NULL, 0, cache_worker, request, 0, NULL)) != NULL"),
        ("pthread_join(th[w], NULL);", "join_worker(th[w]);"),
        ("pthread_join(thread, NULL) == 0", "join_worker(thread)"),
        ("mmap(NULL, sizeof(spu_context), PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0)",
         "VirtualAlloc(NULL, sizeof(spu_context), MEM_COMMIT|MEM_RESERVE, PAGE_NOACCESS)"),
        ("MAP_FAILED", "NULL"),
        ("munmap(inaccessible, sizeof(spu_context)) == 0", "VirtualFree(inaccessible, 0, MEM_RELEASE)"),
        ("cache_fixture_lock = &s_mfc_claim_lock;", "cache_fixture_lock = &s_mfc_claim_lock;\n    check_additional();"),
    )
    for orig, new in changes:
        if orig not in test:
            raise ValueError(f"Missing upstream fixture anchor: {orig}")
        test = test.replace(orig, new)
    # The upstream slot test is already renamed with its own #define.
    pos = test.rindex("int main(void)")
    test = test[:pos] + "static int lookup_main(void)" + test[pos+len("int main(void)"):]
    header = """#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>
static int join_worker(HANDLE t) {
    DWORD code;
    if (WaitForSingleObject(t, 12000) != WAIT_OBJECT_0 ||
        !GetExitCodeThread(t, &code) || code != 0 || !CloseHandle(t)) abort();
    return 1;
}
"""
    tail = r"""
int main(void) {
    int status = lookup_main();
    if (status || !allocated || allocated != retired || s_mfc_slots != NULL) return 1;
    for (size_t i = 0; i < allocated; ++i)
        if (!VirtualFree(pages[i], 0, MEM_RELEASE)) return 1;
    printf("PASS native slot lifetime, %zu guarded releases, no live engines\n", retired);
    return 0;
}
"""
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT/"registry.inc").write_text(registry, encoding="utf-8")
    (OUT/"lifetime.c").write_text(header + test + tail, encoding="utf-8")


def run():
    for flag in (None, "0", "1"):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("SPU_", "TP_"))}
        if flag is not None:
            env["SPU_MFC_LOOKUP_CACHE"] = flag
        print(f"SPU_MFC_LOOKUP_CACHE={flag or '<unset>'}", flush=True)
        result = subprocess.run([OUT/"lifetime.exe"], timeout=30, env=env, cwd=OUT,
                                capture_output=True, text=True)
        print(result.stdout, end="")
        if result.returncode:
            print(result.stderr, end="")
            result.check_returncode()


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="store_true")
    if parser.parse_args().run:
        run()
    else:
        prepare()
