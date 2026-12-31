#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
remote="${1:-origin}"

if [[ -n "$(git ls-files -- projects/)" ]]; then
    printf 'Run bootstrap.sh from a checkout that does not track projects/.\n' >&2
    exit 1
fi

index="$(git rev-parse --absolute-git-dir)/sonic-projects-index"
lock="$index.bootstrap"
if ! mkdir -- "$lock"; then
    printf 'Cannot acquire the project checkout lock: %s\n' "$lock" >&2
    exit 1
fi
trap 'rmdir -- "$lock"' EXIT

entries=()
while read -r branch commit directories; do
    [[ -z "$branch" || "$branch" == \#* ]] && continue
    if ! git cat-file -e "$commit^{commit}" 2>/dev/null; then
        git fetch --no-tags -- "$remote" \
            "+refs/heads/$branch:refs/sonic-projects/$branch"
    fi

    read -r -a projects <<< "$directories"
    for project in "${projects[@]}"; do
        tree="$(git rev-parse --verify "$commit:projects/$project")"
        entries+=("$(printf '040000 tree %s\t%s' "$tree" "$project")")
    done
done < projects.lock

project_tree="$(printf '%s\n' "${entries[@]}" | git mktree)"
target="$(printf '040000 tree %s\tprojects\n' "$project_tree" | git mktree)"

# A separate index lets Git update the project files and protect local edits.
export GIT_INDEX_FILE="$index"
previous="$(git write-tree)"
git read-tree -m -u "$previous" "$target"
