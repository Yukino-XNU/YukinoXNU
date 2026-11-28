from dataclasses import dataclass
ARM_PTE_TYPE=0x3
ARM_PTE_TYPE_VALID=0x3
COMPRESSED=0x8000000000000000

def classify(e):
    if e & COMPRESSED:
        return 'compressed', 15
    t=e & ARM_PTE_TYPE
    if t==0: return 'invalid', 6
    if t==2: return 'abnormal', 15
    if t==ARM_PTE_TYPE_VALID: return 'valid', 9
    return 'abnormal', 15

def summarize(entries):
    missing=0; counts={'invalid':0,'valid':0,'compressed':0,'abnormal':0}
    for e in entries:
        if e is None: missing+=1; continue
        k,_=classify(e); counts[k]+=1
    pages=len(entries)
    if missing or counts['compressed'] or counts['abnormal'] or pages!=638:
        return 12 if missing else 15, counts, missing
    if counts['valid']:
        return 9, counts, missing
    return 6, counts, missing

# all four encodings
assert classify(0x0)==('invalid',6)
assert classify(0x1)==('abnormal',15)
assert classify(0x2)==('abnormal',15)
assert classify(0x3)==('valid',9)
assert classify(COMPRESSED)==('compressed',15)
# 638 all invalid
assert summarize([0x0]*638)[0]==6
# any valid -> 9
e=[0x0]*638; e[0]=0x3; assert summarize(e)[0]==9
# missing -> 12
e=[0x0]*638; e[0]=None; assert summarize(e)[0]==12
# compressed -> 15
e=[0x0]*638; e[0]=COMPRESSED; assert summarize(e)[0]==15
# abnormal type 0x2 -> 15
e=[0x0]*638; e[0]=0x2; assert summarize(e)[0]==15
print('HOST_TEST PASS: encodings, 638 count, priority 12>15>9>6')
