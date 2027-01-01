#!/bin/sh
# `x.method(name)` for a name only the run tells, on a value of any kind, in a program that spells 60 methods of the
# builtins and has N classes. Each name gets a wrapper def of the compiler's own (desugar_builtin_method_obj), and what
# the next one asks (the versions of its name, which method of the program may take it) must be answered from the
# program as it was read, not from a walk of it made again after each wrapper.
n=${1:-100}
names='size length first last min max sum reverse to_a sort uniq compact flatten shuffle sample any? all? none? one? empty? count
keys values invert upcase downcase capitalize swapcase chars bytes lines strip lstrip rstrip chomp chop squeeze succ next ord hex oct
to_s to_i to_f to_sym inspect hash frozen? dup itself class nil? object_id abs ceil floor round truncate'
echo 'class Box'
for m in $names; do echo "  def $m = 7"; done | grep -vE 'object_id|def (hash|class|dup|clone|itself|inspect|frozen\?|nil\?) '
echo 'end'
echo "NAMES = %i[$(echo $names)]"
echo 'def pick(i) = [[1, 2], "abc", { a: 1 }, Box.new][i % 4]'
echo 'def ask(x, name) = x.respond_to?(name) ? x.method(name).arity : 0'
echo 't = 0'
echo 'NAMES.each_with_index { |name, i| t += ask(pick(i), name).abs }'
i=0
while [ "$i" -lt "$n" ]; do
  echo "class K$i"
  for m in a b c d e f g h; do echo "  def $m$i(x) = x + $i"; done
  echo "end"
  echo "t += K$i.new.a$i($i)"
  i=$((i + 1))
done
echo 'puts t'
