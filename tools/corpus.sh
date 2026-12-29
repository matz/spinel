#!/bin/sh
# corpus.sh -- the programs a corpus-wide check compiles, one path a line.
#
#   tools/corpus.sh [DIR...]
#
# The .rb files directly in each DIR. With no DIR, the whole corpus: test/,
# benchmark/, the packages' tests, and the single-file optcarrot where it has
# been built. Paths are relative to the current directory.
#
# No glob of the names stands on a command line: the corpus's names outgrew
# ARG_MAX on macOS and the BSDs, where `ls test/*.rb` fails, and a check that
# drops the error passes on whatever else it lists. OpenBSD's sh has no
# printf builtin to list them either.
if [ $# -eq 0 ]; then
  [ -f build/optcarrot-single.rb ] && echo build/optcarrot-single.rb
  set -- test benchmark packages/*/test
fi
find "$@" -maxdepth 1 -name '*.rb' -type f | LC_ALL=C sort
