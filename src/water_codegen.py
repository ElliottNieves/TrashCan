"""Produce host-only arithmetic variants for the verified water/oil workers.

prepare(source) is called on the unmodified generated source. The standalone
entry point writes only a test fixture, never the generated SPU worker.
Use TP_WATER_RZ=1 to accelerate, 2 to compare every changed block while keeping
reference values. Unset and all other values retain original arithmetic.
"""
from hashlib import sha256
from pathlib import Path
import re
import sys


IMAGE = 'spu_6c2f7636aa1f44609b4f484c186a8fddd760676e039f405696f412e24f586270'
DIGEST = '8b3850b44637afbd51cfcd732a58ab68ba98208e6384809f3d8ec0a7a819d860'
EAST_IMAGE = 'spu_2242873bc10c2eb7749ff956f7bc6e9e31a9b2bcffd33b90b7057e41c0a45a0f'
EAST_DIGEST = '94622b145f06a2f7731de3db436ae625211b7f82de996919dee255a955f7376b'
ARITH = {'fa', 'fs', 'fm', 'fma', 'fms', 'fnms'}
# Restrict the optimized ranges to straight-line, register-only helpers.
# AVX2 estimates and conversions are bit operations or exact f64 widening.
PURE = ARITH | set('ai and andc andi ceqi cflts cfltu clgt csflt cwd fceq fcgt fi frest '
                   'frsqest fsmbi il ila ilhu iohl or ori rotmai rotqbyi selb shli shlqbyi '
                   'shufb xor'.split())
REG = re.compile(r'ctx->gpr\[(\d+)\]')
LINE = re.compile(r' +ctx->gpr\[(\d+)\] = spu_(\w+)\(([^;]+)\);')
HEADER = r'''
#include "grid_math.h"
#include "worker_math.h"
#include "water_insert.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef void (*tp_water_fn)(u128*);
static __declspec(thread) int tp_water_mode=-1;
static __declspec(noinline) int tp_water_init(void) {
    const char *mode=getenv("TP_WATER_RZ");
    tp_water_mode = mode && !strcmp(mode,"1") ? 1 : mode && !strcmp(mode,"2") ? 2 : 0;
    return tp_water_mode;
}
// Mode 2 compares all 128 registers and retains the original result.
static __declspec(noinline) void tp_water_check(u128 *g, tp_water_fn original,
                                               tp_water_fn fast, const char *name) {
    static __declspec(thread) unsigned long long count;
    u128 test[128];
    memcpy(test,g,sizeof test);
    fast(test);
    original(g);
    if(memcmp(g,test,sizeof test)) {
        fprintf(stderr,"[water-rz] mismatch block=%s, disabling on this thread\n",name);
        tp_water_mode=0;
        return;
    }
    ++count;
    if(!(count & (count-1))) fprintf(stderr,"[water-rz] matched=%llu per thread\n",count);
}
static inline void tp_water_run(u128 *g,tp_water_fn ref,tp_water_fn fast,const char *name) {
    int mode=tp_water_mode;
    if(__builtin_expect(mode<0,0))mode=tp_water_init();
    if(mode==1)fast(g);
    else if(mode==2)tp_water_check(g,ref,fast,name);
    else ref(g);
}
#include "water_repeat.h"
'''


def repeat_region(rows, first):
    """Wrap a register-only run. Never combine loads or the exit test."""
    inputs, outputs = set(), set()
    for dest, op, args, _ in rows:
        if not op:
            continue
        if op not in {'fs', 'fm', 'fma', 'rotqbyi', 'fcgt'}:
            raise ValueError('Unexpected operation in liquid comparison')
        inputs.update({int(r) for r in REG.findall(args)} - outputs)
        outputs.add(dest)
    if outputs != set(range(first, first + 9)) or inputs != {9, 11, first + 9, first + 10}:
        raise ValueError('Review the live registers in the liquid comparison')
    return ['        {',
            '            static __declspec(thread) tp_water_memo memo;',
            f'            u128 *dst=ctx->gpr+{first};',
            '            int hit=tp_water_hit(&memo,ctx->gpr,dst);',
            '            if(hit && tp_water_mode==1) memcpy(dst,memo.out,sizeof memo.out);',
            '            else {',
            *('        ' + line for _, _, _, line in rows),
            '                tp_water_remember(&memo,ctx->gpr,dst,hit);',
            '            }',
            '        }']


def generate(source,eastern=False):
    image=EAST_IMAGE if eastern else IMAGE
    if sha256(source.encode()).hexdigest() != (EAST_DIGEST if eastern else DIGEST):
        raise ValueError('Review the changed water/oil worker before specializing')
    # The eastern 14,288-byte worker has its own arithmetic boundaries.
    # Exclude the short estimate chains in either layout.
    polynomial, tail, estimate = ('1870','1E7C','2788') if eastern else ('17A0','1DC4','26E0')
    rows, out, definitions, fixtures = [], [], [HEADER], []
    repeated = []
    pc = None

    def flush():
        arithmetic = sum(op in ARITH for _, op, _, _ in rows)
        # Only the first two comparisons at this site have demonstrated
        # repeated inputs. The third uses overlapping sources and outputs.
        if pc == '0824' and arithmetic == 4 and len(repeated) < 2:
            first = (18, 29)[len(repeated)]
            out.extend(repeat_region(rows, first))
            repeated.append(first)
            rows.clear()
            return
        # Keep the short reciprocal-square-root chain and marginal regions on
        # their original paths. The MXCSR switch is expensive in short runs.
        if (arithmetic < 6 or (eastern and pc == '0DB8' and arithmetic == 8)
                or (pc == polynomial and arithmetic < 27)
                or (pc == tail and arithmetic < 20) or pc == estimate):
            out.extend(line for _, _, _, line in rows)
            rows.clear()
            return
        name = f'water_{pc}_{len(fixtures)}'
        original, fast = [], []
        # Number the values in each GPR. Reuse only a bit-identical expression
        # whose previous result is still live, including all four lanes.
        values = list(range(128))
        expressions = {}
        saved = 0
        for dest, op, args, line in rows:
            if not op:
                continue
            original.append(line.replace('ctx->gpr', 'g'))
            key = op, REG.sub(lambda m: f'v{values[int(m[1])]}', args)
            value = expressions.setdefault(key, 128 + len(expressions))
            if value in values:
                fast.append(f'        g[{dest}] = g[{values.index(value)}];')
                saved += int(op in ARITH)
            else:
                fn = f'tp_{op}' if op in ARITH else 'tp_shuffle' if op == 'shufb' else f'spu_{op}'
                attr = '[[clang::always_inline]] ' if op in ARITH else ''
                fast.append(f"        {attr}g[{dest}] = {fn}({args.replace('ctx->gpr', 'g')});")
            values[dest] = value
        definitions.extend([f'static __declspec(noinline) void ref_{name}(u128 *g) {{',
                            *original, '}',
                            f'static __declspec(noinline) void fast_{name}(u128 *g) {{',
                            '        unsigned saved=tp_begin_rz();', *fast,
                            '        _mm_setcsr(saved);', '}'])
        out.append(f'        tp_water_run(ctx->gpr,ref_{name},fast_{name},"{name}");')
        fixtures.append(f'    {{"{name}",ref_{name},fast_{name},{arithmetic},{saved}}},')
        rows.clear()

    for line in source.splitlines():
        m = LINE.fullmatch(line)
        if m and m[2] in PURE and re.fullmatch(r'(?:v|0x[0-9a-fA-F]+|[0-9 ,\-])+', REG.sub('v', m[3])):
            rows.append((int(m[1]), m[2], m[3], line))
        elif line.strip() in ('/* nop */;', '/* branch hint (ignored) */;'):
            rows.append((None, None, None, line))
        else:
            flush()
            if line.startswith('void ' + image + '_spu_func_'):
                pc = line.split('(')[0][-4:]
            out.append(line)
    flush()
    if repeated != [18, 29]:
        raise ValueError('Review the repeated liquid comparisons')
    if eastern:
        if len(fixtures)!=9 or not any('water_0DB8_' in f and ',80,0}' in f for f in fixtures):
            raise ValueError('Review eastern arithmetic coverage')
    elif len(fixtures) != 9 or not any('water_17A0_' in f and ',27,12}' in f for f in fixtures):
        raise ValueError('Review the polynomial common subexpressions')
    return '\n'.join(out) + '\n', '\n'.join(definitions), '\n'.join(fixtures)


def insert_masks(body):
    """Track CWD/CDD only within a straight-line run of register writes.

    A store to LS cannot change a register. Forget masks at every label,
    branch, call or unknown statement, including an arithmetic block that
    uses the register file directly. Never remove a guest register write.
    """
    controls = {}
    result = []
    for line in body.splitlines():
        match = LINE.fullmatch(line)
        if match:
            dst, op, args = match.groups()
            if op == 'shufb':
                operands = args.split(', ')
                mask = REG.fullmatch(operands[-1]) if len(operands) == 3 else None
                kind = controls.get(mask[1]) if mask else None
                fn = {'cwd':'tp_insert_word', 'cdd':'tp_insert_pair'}.get(kind, 'tp_shuffle')
                line = line.replace('spu_shufb(', fn+'(')
            if op in ('cwd','cdd'):
                line = line.replace('spu_'+op+'(', 'tp_'+op+'(')
            controls[dst] = op
        elif not line.strip().startswith(('/* nop */;', '/* branch hint (ignored) */;', 'spu_ls_write128(')):
            controls.clear()
        result.append(line)
    return '\n'.join(result)+'\n'


def prepare(source,eastern=False):
    body, definitions, _ = generate(source,eastern)
    body = insert_masks(body)
    if body.count('tp_insert_word(') != 26 or body.count('tp_insert_pair(') != 6:
        raise ValueError('Review water/oil insert masks')
    include = '#include "spu_helpers.h"'
    return body.replace(include, include + '\n' + definitions)


if __name__ == '__main__':
    source = (Path(sys.argv[1]) / IMAGE / 'spu_recomp.c').read_text()
    try:
        prepare(source + ' ')
    except ValueError:
        pass
    else:
        raise AssertionError('Worker digest guard failed')
    worker = prepare(source)
    sensitive = re.compile(r'^.*(?:SPU_DIRECT|SPU_RET|spu_wrch\(|spu_rdch\(|spu_ls_|'
                           r'spu_drain_call|spu_indirect_branch).*$', re.M)
    baseline = sensitive.findall(source)
    if not baseline or sensitive.findall(worker) != baseline:
        raise AssertionError('Control, memory or channel operations changed')
    print(f'PASS {len(baseline)} control, memory and channel lines preserved')
    _, definitions, fixtures = generate(source)
    output = Path(sys.argv[2])
    output.write_text(definitions + '\nstatic const struct { const char *name; tp_water_fn ref,fast; '
                      'int ops,saved; } blocks[]={\n' + fixtures + '\n};\n')
