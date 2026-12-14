"""Map PSPRECOMP_HOST_PROFILE samples onto the MSVC linker map (stdlib only).

Usage: host_profile.py <samples.txt> <socom-ftb.map> [top_n]

Prints the hottest symbols and the hottest object files (generated AOT units,
host sources, runtime library) by share of samples.
"""
import bisect
import collections
import re
import sys

SYMBOL = re.compile(
    r'^\s*[0-9a-fA-F]{4}:[0-9a-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{16})\s+(?:f\s+)?(?:i\s+)?(\S+)?\s*$')
PREFERRED = re.compile(r'Preferred load address is ([0-9a-fA-F]+)')


def load_map(path):
    base = 0x140000000
    symbols = []
    with open(path, encoding='utf-8', errors='replace') as handle:
        for line in handle:
            preferred = PREFERRED.search(line)
            if preferred:
                base = int(preferred.group(1), 16)
                continue
            match = SYMBOL.match(line)
            if not match:
                continue
            address = int(match.group(2), 16)
            if address < base:
                continue
            symbols.append((address - base, match.group(1), match.group(3) or '?'))
    symbols.sort()
    return symbols


def main():
    samples_path, map_path = sys.argv[1], sys.argv[2]
    top_n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    symbols = load_map(map_path)
    starts = [entry[0] for entry in symbols]
    by_symbol = collections.Counter()
    by_object = collections.Counter()
    total = 0
    with open(samples_path, encoding='utf-8') as handle:
        for line in handle:
            if line.startswith('#') or not line.strip():
                continue
            rva_text, count_text = line.rsplit(None, 1)
            count = int(count_text)
            total += count
            if rva_text.startswith('mod:'):
                # Outside the executable, attributed by the sampler to its DLL.
                by_symbol[f'<{rva_text[4:]}>'] += count
                by_object[f'<{rva_text[4:]}>'] += count
                continue
            rva = int(rva_text, 16)
            index = bisect.bisect_right(starts, rva) - 1
            if index < 0 or rva - starts[index] > 0x400000:
                by_symbol['<outside image: system DLL or driver>'] += count
                by_object['<outside image>'] += count
                continue
            _, name, obj = symbols[index]
            by_symbol[f'{name}  [{obj}]'] += count
            obj_key = 'generated_unit_*.obj' if obj.startswith('generated_unit_') else obj
            by_object[obj_key] += count
    print(f'{total} samples')
    print('\n== by object ==')
    for name, count in by_object.most_common(15):
        print(f'{100.0 * count / total:6.2f}%  {name}')
    print('\n== by symbol ==')
    for name, count in by_symbol.most_common(top_n):
        print(f'{100.0 * count / total:6.2f}%  {name[:160]}')


if __name__ == '__main__':
    main()
