#!/usr/bin/env bash
# Scope only the real runtime suites. Explicit full validation always runs.
# Invalid event data or Git history fails the command; no speculative fallback.
set -euo pipefail

if [[ "$GITHUB_EVENT_NAME" == workflow_dispatch ]]; then
    echo 'affected=true' >> "$GITHUB_OUTPUT"
    exit 0
fi

case "$GITHUB_EVENT_NAME" in
    pull_request)
        if jq -e '[.pull_request.labels[].name] | index("ci/full") != null' "$GITHUB_EVENT_PATH" >/dev/null; then
            echo 'affected=true' >> "$GITHUB_OUTPUT"
            exit 0
        fi
        before="$(jq -er '.pull_request.base.sha' "$GITHUB_EVENT_PATH")"
        after="$(jq -er '.pull_request.head.sha' "$GITHUB_EVENT_PATH")"
        # Use the entire PR delta, so a final HEAD never inherits stale tests
        # from an older candidate. Scope checkout uses full Git history.
        comparison="$before...$after"
        ;;
    push)
        before="$(jq -er '.before' "$GITHUB_EVENT_PATH")"
        after="$(jq -er '.after' "$GITHUB_EVENT_PATH")"
        comparison="$before..$after"
        ;;
    *)
        echo "Unsupported workflow event: $GITHUB_EVENT_NAME" >&2
        exit 1
        ;;
esac

changed="$(mktemp)"
trap 'rm -f "$changed"' EXIT
git diff --no-renames --name-only -z "$comparison" -- > "$changed"
while IFS= read -r -d '' path; do
    for scope in "$@"; do
        if [[ "$path" == $scope ]]; then
            echo 'affected=true' >> "$GITHUB_OUTPUT"
            exit 0
        fi
    done
done < "$changed"
echo 'affected=false' >> "$GITHUB_OUTPUT"
