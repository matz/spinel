# An Array asks an operand with to_ary for the == it has at that call, and a to_ary read by attr_reader counts.
class Reader
  attr_reader :to_ary
  def initialize = @to_ary = [1]
  def ==(o) = true
end
p [1] == Reader.new, [1] != Reader.new
class Later
  def to_ary = [1]
end
p [1] == Later.new
class Later
  def ==(o) = true
end
p [1] == Later.new
class Cmp
  include Comparable
  def to_ary = [1]
  def <=>(o) = 0
end
def f(a) = [1] == a
p f(Cmp.new)
class Cmp
  def ==(o) = false
end
p f(Cmp.new)
