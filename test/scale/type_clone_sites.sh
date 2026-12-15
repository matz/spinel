#!/bin/sh
# Each method tests a poly parameter and gets an Integer and a Float copy.
# Looking up its calls should not visit the calls of all the other methods.
awk -v n="${1:-100}" 'BEGIN {
  for (i = 0; i < n; i++) {
    print "def pick" i "(x) = x.is_a?(Integer) ? x + 1 : x * 0.5"
    print "p pick" i "(1), pick" i "(2.0)"
  }
}'
