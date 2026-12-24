#!/bin/sh
# N classes, each defining its own method twice, and a macro of Module that
# asks method_defined? of a name only the run knows, called in each class
# body. The body is copied to each class, and each copy asks of its own
# class: only the names that class's chain may hold, not each versioned name
# of the program.
n=${1:-200}
echo "class Module; def has(m) = method_defined?(m); end"
i=0
while [ "$i" -lt "$n" ]; do
  echo "class C$i; def m$i = $i; end"
  echo "class C$i; def m$i = $i + 1; p has(:m$i); end"
  i=$((i + 1))
done
