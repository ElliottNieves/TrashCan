"""Live-lane subtraction for the guarded 0x6A8C worker in the US 0x664d80 job.

Call fuse_6a8c on the second function returned by specialize_6a8c. The
original digest check and nine selector guards must remain in place.
"""
import re


def once(src, old, new):
    if src.count(old) != 1:
        raise ValueError("Review 6A8C lane anchor " + old[:64])
    return src.replace(old, new)


# The upper half of each of these eight subtractions is dead on the
# back edge. The following iteration takes only lanes 0 and 1 under
# the guarded v60/v61 pair selectors. On exit all four lanes are live.
SUB = ((13,17,87), (16,98,27), (35,73,74), (37,89,88),
       (36,22,27), (18,6,87), (11,72,74), (5,5,88))
PAIRS = ((3,37,13,60), (91,5,18,61), (39,16,35,60), (4,36,11,61))


def fuse_6a8c(fast):
    for i,mask in ((60,'3,2,1,0,7,6,5,4,19,18,17,16,23,22,21,20'),
                   (61,'7,6,5,4,3,2,1,0,23,22,21,20,19,18,17,16')):
        for guard in (f'static const uint8_t m{i}[16]={{{mask}}};',
                      f'if(memcmp(&ctx->gpr[{i}],m{i},16)){{baseline_6A8C(ctx);return;}}',
                      f'u128 v{i}; memcpy(&v{i},m{i},16);'):
            if fast.count(guard)!=1:
                raise ValueError('Missing guarded 6A8C pair mask')
    head,tail=fast.split('    do {\n')
    body,end=tail.split('        if (v91._u32[0] == 0) break;\n')
    # Changing any of the intermediate consumers needs a fresh liveness review.
    for dest,left,right,mask in PAIRS:
        line=f'v{dest} = tp_shuffle(v{left}, v{right}, v{mask});'
        if body.count(line)!=1:
            raise ValueError('Review 6A8C low pair')
    anchor='        v22 = spu_or(v75, v79);'
    locations=[]
    for target,a,b in SUB:
        line=f'        [[clang::always_inline]] v{target} = tp_fs(v{a}, v{b});\n'
        locations.append(body.index(line))
        after=body.split(line)[1]
        if re.search(rf'\bv{target}\b',after) or re.search(
                rf'\bv(?:{a}|{b}) = ',after.split(anchor)[0]):
            raise ValueError(f'Review 6A8C carry v{target}')
        body=once(body,line,'')
    if locations!=sorted(locations):
        raise ValueError('Review 6A8C subtraction order')
    # Diagnostics must still see every vector operation in the lifted order.
    full=[f'            [[clang::always_inline]] v{o} = tp_fs(v{a}, v{b});'
          for o,a,b in SUB]
    args={o:(a,b) for o,a,b in SUB}
    first,restore,packed=[],[],[]
    for dest,lo,hi,mask in PAIRS:
        gather=f'tp_shuffle(v{lo}, v{hi}, v{mask});'
        first.append(f'    u128 hold{dest}={gather}')
        restore.append(f'            hold{dest}={gather}')
        body=once(body,f'v{dest} = {gather}',f'v{dest} = hold{dest};')
        a,b=args[lo]
        c,d=args[hi]
        packed += [
            f'            [[clang::always_inline]] hold{dest} = tp_fs(',
            f'                tp_shuffle(v{a}, v{c}, v{mask}), tp_shuffle(v{b}, v{d}, v{mask}));']
    block='\n'.join(['        if(v91._u32[0]==0 || tp_interval){',
                     *full,*restore,'        }else{',*packed,'        }'])
    body=once(body,anchor,block+'\n'+anchor)
    # SPU compares treat denormals as zero and exponent 255 as finite.
    # Comparing magnitude to zero is an exponent test. Signed compare
    # against +0 is the same as an integer greater than 0x007fffff.
    guards=[]
    for r,raw in ((43,'00'*16),(76,'00'*16),(83,'00000080'*4)):
        if re.search(rf'\bv{r} = ',body+end):
            raise ValueError('6A8C control is now mutable')
        guards.append(f'    static const uint8_t ctrl{r}[16]={{'+','.join(map(str,bytes.fromhex(raw)))+'};')
        guards.append(f'    if(memcmp(&ctx->gpr[{r}],ctrl{r},16)){{baseline_6A8C(ctx);return;}}')
        head=once(head,f'u128 v{r}=ctx->gpr[{r}];',f'u128 v{r};memcpy(&v{r},ctrl{r},16);')
    entry='    uint8_t *ls=ctx->ls;'
    head=once(head,entry,'\n'.join(guards+[entry]))
    body=once(body,'v99 = spu_fcmeq(v101, v76);','''v99 = spu_zero();
        for(int lane=0;lane<4;lane++)
            v99._u32[lane]=((v101._u32[lane]&0x7f800000u)==0)?0xffffffffu:0;''')
    body=once(body,'v7 = spu_fcgt(v65, v76);','''v7 = spu_zero();
        for(int lane=0;lane<4;lane++)
            v7._u32[lane]=((int32_t)v65._u32[lane]>0x007fffff)?0xffffffffu:0;''')
    return head+'\n'.join(first)+'\n    do {\n'+body+'        if (v91._u32[0] == 0) break;\n'+end