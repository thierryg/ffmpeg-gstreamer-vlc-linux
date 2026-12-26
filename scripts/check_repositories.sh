#!/bin/bash
# Open each address of repositories.txt: prints dead links, moved repositories, archived projects.
cd "$(dirname "$0")/.." || exit 1
check() {
    r=$(curl -sL -m 25 -A generic-client -w '\n%{http_code} %{url_effective}' "$1") || { echo "ERROR $1"; return; }
    read -r code final <<<"${r##*$'\n'}"
    [ "$code" = 200 ] || echo "$code $1"
    [ "${final%/}" = "${1%/}" ] || echo "MOVED $1 -> $final"
    [[ $1 = *github.com* ]] && grep -q 'This repository was archived by the owner' <<<"$r" && echo "ARCHIVED $1"
}
export -f check
grep -oE 'https?://[^; ]+' docs/reference-data/repositories.txt | xargs -P 6 -I{} bash -c 'check {}'
