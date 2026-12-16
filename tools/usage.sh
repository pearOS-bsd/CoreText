#!/bin/sh
# usage.sh <dir>...: how many times each CT function is called in the sources below the directories
grep -rhoE "\bCT[A-Z][A-Za-z0-9]*\(" "$@" --include=*.m --include=*.c --include=*.mm --include=*.cpp --include=*.h 2>/dev/null \
  | sed 's/($//' | sort | uniq -c | sort -rn
