module M; def max = [:mm, super]; end
class Hash; include M; end
class Array; def min = [:w, super]; end
f = ARGV.size == 0
a = f ? [3, 1] : 3
p a.min
h = f ? {a: 1, b: 2} : 3
p h.max
