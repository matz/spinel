# a block over an Array of Arrays (or a map of one) inside a method that yields:
# the method is inlined at its call site, its locals renamed, and the block
# parameters are looked up by their own names, so a parameter whose slot holds
# its nil is bound and declared with it. The C did not build.
def f
  yield
  [[1], [2, 3]].map { |a| a.size }.map { |x| x + 1 }
end
p(f { })
def g
  yield
  [[1, 2]].each.map(&:size)
end
p(g { })
def h
  yield
  [[[1], [2, 3]].map { |a| a.size }.select { |x| x > 1 },
   [[1], [2, 3]].map { |a| a.size }.sort { |x, y| y <=> x },
   [1, 2, 3].combination(2).map(&:sum),
   [1, 2].permutation(2).map(&:sum)]
end
p(h { })
