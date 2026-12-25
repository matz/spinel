# A call ahead of a reopening of Enumerable runs the builtin's method.
p({ b: 2, a: 1 }.count)
p({ b: 2, a: 1 }.minmax)
module Enumerable
  def count = :pc
  def minmax = :pm
end
