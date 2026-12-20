# A method whose body is `instance_exec(<args>, &b)` with an argument
# that reads a parameter inside an expression binds the block's
# parameters to that expression's value.
class Mix
  def initialize = @base = 5
  def fire(x, &b)
    instance_exec((nil; x), &b)
  end
  def shift(x, &b) = instance_exec(x + 1, &b)
  def wrap(x, &b) = instance_exec((x), &b)
  def many(x, &b) = instance_exec((nil; x), @base, 7, &b)
  def plain(x, &b) = instance_exec(x, &b)
  def plus(v) = v + @base
end
m = Mix.new
p m.fire(10) { |a| a + 1 }
p m.shift(10) { |a| a * 2 }
p m.wrap(3) { |a| a + @base }
p m.many(10) { |a, q, r| plus(a) + q + r }
p m.plain(4) { |a| plus(a) }
