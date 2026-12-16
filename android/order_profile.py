"""Build an LLD function order from simpleperf report-sample text and its exact unstripped libmain.so."""
import argparse
import bisect
from collections import Counter
from pathlib import Path
import re
import subprocess


def function_order(binary, reports):
    symbols = subprocess.check_output(
        ["nm", "-nS", "--defined-only", binary], text=True
    ).splitlines()
    funcs = []
    for row in symbols:
        fields = row.split()
        if len(fields) == 4 and fields[2] in ("t", "T") and int(fields[1], 16):
            funcs.append((int(fields[0], 16), int(fields[1], 16), fields[3]))
    starts = [f[0] for f in funcs]
    counts = Counter()
    for path in reports:
        text = path.read_text()
        for match in re.finditer(r"  vaddr_in_file: (?:0x)?([0-9a-f]+)\n  file: [^\n]*/libmain\.so$", text, re.M):
            pc = int(match[1], 16)
            i = bisect.bisect_right(starts, pc) - 1
            if i >= 0 and pc < funcs[i][0] + funcs[i][1]:
                counts[i] += 1
    if not counts:
        raise ValueError("no libmain.so samples matched the binary")
    # Keep tiny helpers close to hot code. Avoid overfitting a single hit in
    # the cold tail, and keep adjacent functions together for ties.
    ranked = sorted((i for i in counts if counts[i] >= 3),
                    key=lambda i: (-counts[i] / max(256, funcs[i][1]), i))
    return list(dict.fromkeys(funcs[i][2] for i in ranked))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("reports", type=Path, nargs="+")
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args()
    names = function_order(args.binary, args.reports)
    if not names:
        parser.error("too few samples")
    args.output.write_text("\n".join(names) + "\n")
