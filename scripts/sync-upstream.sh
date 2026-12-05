#!/usr/bin/env bash
# Pulls glebasos's latest changes into the subtree folders of this repository.
#   scripts/sync-upstream.sh              all components
#   scripts/sync-upstream.sh TiSpeech ... only the named ones
# Run it on a clean working tree; resolve any conflicts as in a normal merge.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

components=(
  "OpenTalkIt       https://github.com/glebasos/OpenTalkIt.git       master"
  "TiSpeech         https://github.com/glebasos/TiSpeech.git         master"
  "TalkIt_OSS       https://github.com/glebasos/TalkIt_OSS.git       main"
  "TiSpeech.Client  https://github.com/glebasos/TiSpeech.Client.git  master"
  "TiSpeech.Host    https://github.com/glebasos/TiSpeech.Host.git    master"
)

if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
  echo "Commit or stash your changes first." >&2
  exit 1
fi

for line in "${components[@]}"; do
  read -r prefix url branch <<<"$line"
  if [[ $# -gt 0 && ! " $* " =~ " $prefix " ]]; then continue; fi
  remote="upstream-$(echo "$prefix" | tr 'A-Z_.' 'a-z--')"
  git remote get-url "$remote" >/dev/null 2>&1 || git remote add "$remote" "$url"
  git fetch --quiet "$remote" "$branch"
  echo "== $prefix ($remote/$branch)"
  git subtree pull --prefix="$prefix" "$remote" "$branch" \
    -m "Merge upstream $prefix ($(git rev-parse --short "$remote/$branch"))"
done
