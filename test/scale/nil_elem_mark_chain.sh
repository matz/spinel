#!/bin/sh
# A chain of n methods, each answering one of eight calls of the one below,
# down to an object-Array ivar, with a nil push through the top of the chain.
# The nil-element back-mark walk follows each answered method body: without
# value-origin deduplication it revisits each call 8^n times across the depth
# cap.
n=${1:-8}
printf 'class Item; end\nclass Box\n  def initialize\n    @a = [Item.new]\n  end\n  def arr_0(x) = @a\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf '  def arr_%d(x)\n    case x %% 8\n' "$i"
  b=0
  while [ "$b" -lt 7 ]; do
    printf '    when %d then arr_%d(x + %d)\n' "$b" "$j" "$((b + 1))"
    b=$((b + 1))
  done
  printf '    else arr_%d(x + 8)\n    end\n  end\n' "$j"
  i=$((i + 1))
done
printf 'end\nb = Box.new\nb.arr_%d(ARGV.size) << nil\np b.arr_%d(1).size\n' "$n" "$n"
