# A splat and Kernel#Array ask a Hash the to_a the program gives the class.
def list(*a) = a
def pass(*a) = list(*a)
h = { a: 1 }
p [*h], list(*h), Array(h)
class Hash; def to_a = [:hash, size]; end
x = [h, 3][0]
p [*h], [0, *x, 9], list(*h), list(1, *x), pass(*h), Array(h), Array(x)
a, b = *h
p a, b
p [*nil], [*3], [*[1, 2]], [*1..3], list(*nil), Array(nil), Array(4), Array([5])
p(case :hash when *h then :found else :none end)
n = 0
p [*(n += 1; h)], n
class Hash; def to_a = nil; end
p [*h], Array(h)
