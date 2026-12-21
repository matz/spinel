# Comparable#== compares identity without a call of equal?, so a class's own
# equal? does not change what `alias eql? ==` answers.
class Same
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def equal?(o) = true
  def <=>(o) = o.is_a?(Same) ? v <=> o.v : nil
  def hash = 0
  alias eql? ==
end
a = Same.new(1)
b = Same.new(2)
h = { a => :a }
p h[a], h[b], h[Same.new(1)]
p [a, b, Same.new(2)].uniq.size
p a.eql?(a), a.eql?(b), a.eql?(Same.new(1)), a.eql?(5), a.eql?(nil)

# the receiver itself, where <=> does not answer 0
class Odd
  include Comparable
  def equal?(o) = false
  def <=>(o) = 1
  def hash = 0
  alias eql? ==
end
x = Odd.new
p x.eql?(x), x.eql?(Odd.new), { x => 1 }[x], { x => 1 }[Odd.new]
