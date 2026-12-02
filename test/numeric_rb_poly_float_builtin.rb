# A program with a Numeric subclass loads builtins/numeric.rb; a poly call
# of one of its names on an Integer or Float is still the builtin's
# (Float#infinite? is 1 for Infinity, where Numeric's answers nil), and a
# program's own Numeric method still reaches both.
class Inf < Numeric
  def infinite? = 1
end
[1.0 / 0, -1.0 / 0, 2.5, 3, Inf.new].each { |x| p [x.infinite?, x.finite?] rescue p $! }
class Numeric
  def double = self * 2
end
[1.5, 2].each { |x| p x.double }
