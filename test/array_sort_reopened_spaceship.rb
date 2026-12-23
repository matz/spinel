# sort, min, max and sort_by over Arrays ask a reopened Array#<=> once it is
# defined, and the builtin order before; an Array beside a Hash compares as nil.
xs = [[3], [1, 1], [2]]
p xs.sort, xs.min, [[[2], 1], [[1], 2]].sort
class Array; def <=>(o) = o.is_a?(Array) ? o.size <=> size : nil; end
p xs.sort, xs.max, [[[2], 1], [[1], 2]].sort_by { |a| a }
p(([[1], {a: 1}].sort rescue $!.class))
