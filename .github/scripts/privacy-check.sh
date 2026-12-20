#!/bin/bash
# Fails if the repository would expose personal data: a commit made with a
# real e-mail address, or an e-mail address or home-directory path in a file.
set -euo pipefail
fail=0
allowed='(@users\.noreply\.github\.com|^noreply@github\.com|^noreply@anthropic\.com)$'

bad=$(git log --all --format='%ae%n%ce' | sort -u | grep -Ev "$allowed" || true)
if [ -n "$bad" ]; then
    echo "::error::commits made with a non-noreply e-mail address:"
    echo "$bad"
    fail=1
fi

emails=$(git grep -IhoE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}' -- . ':!.github/scripts/privacy-check.sh' \
    | sort -u | grep -Ev "$allowed" || true)
if [ -n "$emails" ]; then
    echo "::error::e-mail addresses in tracked files:"
    echo "$emails"
    fail=1
fi

if git grep -InE '(/home/[a-z_][a-z0-9_-]*|/Users/[A-Za-z0-9._-]+|C:\\Users\\)' -- . ':!.github/scripts/privacy-check.sh'; then
    echo "::error::home-directory paths in tracked files (above)"
    fail=1
fi

[ "$fail" = 0 ] && echo "privacy check: clean"
exit "$fail"
