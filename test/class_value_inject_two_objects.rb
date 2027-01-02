# `inject(init, sym) { }` on a class with its own, an object with its own, by include or
# by method_missing, and a builtin: each of the program's takes the block, the builtin ignores it.
class Own
  def self.inject(*a) = [a, yield(1, 2)]
end
class Inst
  def inject(*a) = [:inst, a, yield(5, 6)]
end
def fold(t) = t.inject(10, :+) { |a, b| a * b }
p fold(Inst.new), fold([1, 2]), fold(Own)
class Own2
  def self.reduce(a, b = nil) = [a, b, yield(3, 4)]
end
module Foldy
  def reduce(*a) = [:mod, a, yield(5, 6)]
end
class Mixed; include Foldy; end
class Kid < Mixed
  def reduce(*a) = [:kid, super]
end
class Bag
  include Enumerable
  def each = [1, 2, 3].each { |x| yield x }
end
def written(t) = t.reduce(10, :+) { |m, y| m * y }
def splatted(t, a) = t.reduce(*a) { |m, y| m * y }
[Mixed.new, Kid.new, [1, 2], Own2, Bag.new, 1..3, { a: 1 }.values].each { |t| p written(t), splatted(t, [7, :+]) }
