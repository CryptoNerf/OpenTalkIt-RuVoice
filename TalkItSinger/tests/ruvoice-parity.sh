#!/bin/sh
# Checks the C++ Russian front end (ruvoice) against the C# one byte for byte:
# builds both, writes a corpus from the bundled dictionaries (SCALE 10 is about
# 74,000 texts; 372 covers every dictionary form, about 2.5 million), adds the
# C# tests' sentences, and compares. Needs .NET in ~/.dotnet.
#   TalkItSinger/tests/ruvoice-parity.sh [SCALE] [--update-sample]
# --update-sample also rewrites tests/data/ruvoice-golden.tsv, the sample ctest compares.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
scale=${1:-10}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export DOTNET_ROOT="${DOTNET_ROOT:-$HOME/.dotnet}"
dotnet="$DOTNET_ROOT/dotnet"

cmake --build "$root/TalkItSinger/build" --target RuVoiceCheck >/dev/null
"$dotnet" build -c Release "$root/TiSpeech.Russian/tools/DumpGolden" >/dev/null
check="$root/TalkItSinger/build/tests/ruvoice-check"

"$check" corpus "$work/corpus.txt" "$scale"
python3 - "$root/TiSpeech.Russian/tests" >"$work/tests.txt" <<'PY'
import glob, re, sys
texts = set()
for f in glob.glob(sys.argv[1] + '/**/*.cs', recursive=True):
    for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', open(f, encoding='utf-8').read()):
        if re.search('[а-яёА-ЯЁ]', m.group(1)) and '\\' not in m.group(1):
            texts.add(m.group(1))
print('\n'.join(sorted(texts)))
PY
cat "$work/tests.txt" >>"$work/corpus.txt"
"$root/TiSpeech.Russian/tools/DumpGolden/bin/Release/net10.0/dumpgolden" "$work/corpus.txt" "$work/golden.tsv"
"$check" compare "$work/golden.tsv"
if [ "$2" = "--update-sample" ]; then
    tests=$(wc -l <"$work/tests.txt")
    { awk 'NR%160==0' "$work/golden.tsv"; tail -n "$tests" "$work/golden.tsv"; } >"$here/data/ruvoice-golden.tsv"
    echo "wrote $here/data/ruvoice-golden.tsv"
fi
