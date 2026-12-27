"""Fixed 3 x 64 one-byte vote used in the reports, independent of the root CLI revision."""
from collections import defaultdict
from itertools import combinations
from pathlib import Path
import sys
import lz4.block
import stride

PAGE = 4096
BITS = 1
REGION = 64
OFFSETS = (1024, 2048, 3072)
MIN_SCORE = 0.5
MIN_S, MAX_S = 2, 32
POSITIONS = [start+i for start in OFFSETS for i in range(REGION)]
TAB = [tuple(s for s in range(2, 33) if distance % s == 0)
       for distance in range(POSITIONS[-1]-POSITIONS[0]+1)]
OPP = [0]*33
for left, right in combinations(POSITIONS, 2):
    for step in TAB[right-left]:
        OPP[step] += 1


def decide_stride(page):
    positions = defaultdict(list)
    for i in POSITIONS:
        positions[page[i]].append(i)
    votes = [0]*33
    for indices in positions.values():
        for i,j in combinations(indices, 2):
            for s in TAB[j-i]:
                votes[s] += 1
    winner = max(range(2, 33), key=lambda s: votes[s]/OPP[s])
    score = votes[winner]/OPP[winner]
    return (winner,score) if score>=MIN_SCORE else (0,0.0)


def compress(data):
    return lz4.block.compress(data,store_size=False)


shuffle = stride.shuffle


def resolve():
    # Keep timing the actual original function when the matching local version exists.
    root = Path(__file__).resolve().parent.parent
    if (root/"stride_norm.py").is_file():
        prior = sys.dont_write_bytecode
        sys.dont_write_bytecode = True
        sys.path.insert(0,str(root))
        try:
            import stride_norm
        finally:
            sys.path.pop(0)
            sys.dont_write_bytecode = prior
        if (getattr(stride_norm,"BITS",None)==BITS and stride_norm.MIN_SCORE==MIN_SCORE
                and stride_norm.POSITIONS==POSITIONS and stride_norm.OPP==OPP):
            return stride_norm
    return sys.modules[__name__]


baseline = resolve()
