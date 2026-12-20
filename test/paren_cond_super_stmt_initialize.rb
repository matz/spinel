# A parenthesized conditional `super` as a statement of initialize, not
# its last one, runs the parent's initialize where the condition holds.
class Base
  def initialize(x) = (@x = x)
end
class Sub < Base
  def initialize(x)
    (ARGV.empty? ? super : nil)
    @y = 1
  end
end
s = Sub.new(21)
p s.instance_variable_get(:@x), s.instance_variable_get(:@y)

class Other < Base
  def initialize(x)
    (x > 100 ? super : nil)
    (super(x * 2) unless x > 100)
    @z = 3
  end
end
o = Other.new(5)
p o.instance_variable_get(:@x), o.instance_variable_get(:@z)
