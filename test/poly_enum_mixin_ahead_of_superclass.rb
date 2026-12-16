# On a receiver of more than one type, a method of Enumerable or Comparable
# that a class includes answers ahead of the same-named method of its superclass.
class Base
  def count = 42
  def first = 43
  def min = 44
end
class Kid < Base
  include Enumerable
  def each; yield 5; end
end
k = [Kid.new, 1][0]
p k.count, k.first, k.min
p Base.new.count
b = [Base.new, 1][0]
p b.count
class RB
  attr_reader :first
  def initialize = @first = :rb
end
class RK < RB
  include Enumerable
  def each; yield 7; end
end
r = [RK.new, []][0]
p r.first
def f(x) = x.count
f(1) if ARGV.size > 99
p f(Kid.new)
class CB
  def between?(a, b) = :base
end
class CK < CB
  include Comparable
  def <=>(o) = 0
end
cc = [CK.new, 1][0]
p cc.between?(1, 2)
