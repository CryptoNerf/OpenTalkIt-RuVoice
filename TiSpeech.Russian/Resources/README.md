# TiSpeech.Russian resources

| File | What | Licence |
|---|---|---|
| `ru_stress_seed.txt` | Hand-curated stress lexicon: frequent forms, ё restoration, and the default reading of frequent homographs. Consulted before `ru_stress.dict`. | Part of this project |
| `ru_stress.dict` | Full form dictionary, about 930,000 Russian word forms with stress, in the `CompactStressDictionary` format. | **CC BY-SA 4.0** (adapted from Wiktionary) |
| `ru_nouns.dict` | Noun forms with case, number, gender and animacy (about 230,000 forms), for number agreement. | **CC BY-SA 4.0** (adapted from Wiktionary) |
| `ru_homographs.dict` | Noun homographs with the case form of each stress reading, for choosing a reading from context. | **CC BY-SA 4.0** (adapted from Wiktionary) |
| `ru_suffixes.dict` | Stress model for unknown words: word ending → stressed vowel from the end, learned from `ru_stress.dict`. | **CC BY-SA 4.0** (derived from Wiktionary data) |
| `ru_stress.manifest.json` | Source, SHA-256, counts and licence of the build. | — |

## Attribution for the `.dict` files

The stress data is adapted from [English Wiktionary](https://en.wiktionary.org/)'s Russian entries, by Wiktionary contributors, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) and the GFDL. It was extracted with [wiktextract](https://github.com/tatuylonen/wiktextract), from the dump published at <https://kaikki.org/dictionary/Russian/>.

Changes:
- Only word forms, the position of their stress, and the case, number, gender and animacy of noun forms are kept.
- Readings are ordered by how often Wiktionary writes them.
- An ending statistic is derived from the forms.
- The data is re-encoded in a compact binary format.

The `.dict` files are distributed under CC BY-SA 4.0.

## Rebuilding

```text
curl -LO https://kaikki.org/dictionary/Russian/kaikki.org-dictionary-Russian.jsonl.gz
dotnet run -c Release --project tools/BuildStressDict -- \
    kaikki.org-dictionary-Russian.jsonl.gz Resources/ru_stress.dict \
    --nouns Resources/ru_nouns.dict --suffixes Resources/ru_suffixes.dict --report report.tsv
```

kaikki.org replaces the dump with newer ones over time. The exact dump the bundled files were built from (SHA-256 in `ru_stress.manifest.json`) is kept locally in the repository's ignored `data-sources/` folder and is attached to the project's GitHub releases.

After a rebuild, run the tests (`tests/TiSpeech.Russian.Tests`). Check new frequent homographs in `report.tsv`, and fix their default in `ru_stress_seed.txt`.
