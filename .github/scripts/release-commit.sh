#!/bin/bash
# release-commit.sh <commit built> <release notes>
# Says "commit=<sha>" for the tag of a release: the commit it was built from, or main as it is now when the workflow
# files have changed since (GitHub refuses a run's own token any other then). The notes say so in that case.
set -euo pipefail

built=$1
notes=$2
repo=${GITHUB_REPOSITORY:-maamo-maker/tonkori-daw}
head=${MAIN_NOW:-$(gh api "repos/$repo/commits/main" -q .sha)}
commit=$built

if [ "$head" != "$built" ]; then
    changed=$(gh api "repos/$repo/compare/$built...$head" -q '[.files[].filename | select(startswith(".github/workflows/"))] | length')

    if [ "$changed" != 0 ]; then
        commit=$head
        printf '\n\nBuilt from commit [%s](https://github.com/%s/commit/%s). Its tag is on a later one, because the build instructions changed while it was being built.\n' \
            "${built:0:8}" "$repo" "$built" >> "$notes"
    fi
fi

echo "commit=$commit"
