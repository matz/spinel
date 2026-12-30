# A method whose body is `instance_exec(args, &b)` binds every kind of
# parameter of the block it is given, from the arguments it hands on.
class C
  def initialize = @v = 7
  def none(&b) = instance_exec(&b)
  def two(&b) = instance_exec(1, 2, &b)
  def one(x, &b) = instance_exec(x, &b)
  def both(x, y, &b) = instance_exec(x, y, &b)
  def swap(x, y, &b) = instance_exec(y, x, &b)
  def ivar(&b) = instance_exec(@v, "s", &b)
  def default(x = 5, &b) = instance_exec(x, &b)
  def default_ivar(x = @v, &b) = instance_exec(x, &b)
  def keyword(&b) = instance_exec(1, k: 2, &b)
end

def say(x)
  puts "say #{x}"
  x
end

c = C.new

# a rest
c.none { |*a| p a }
c.two { |*a| p a }
c.two { |a, *b| p a, b }
c.ivar { |*a| p a }
c.swap(say(1), say("b")) { |*a| p a, @v }
p(c.two { |*a| a.sum + @v })
p(c.one("q") { |*a| a << "z"; next a.size })

# optional and trailing parameters
c.none { |a, b = 3, *d| p [a, b, d] }
c.two { |a, b = 9, d = 8| p [a, b, d] }
c.one(nil) { |a, b = 2| p [a, b] }
c.both(1, 2) { |a, *b, d| p [a, b, d] }

# a lone Array spreads, and a nested pattern takes one apart
c.one([1, 2]) { |a, b| p [a, b] }
c.one([1, 2, 3]) { |a, *b, d| p [a, b, d] }
c.one([1, [2, 3]]) { |(a, (b, d))| p [a, b, d, @v] }
c.both(1, [2, 3]) { |a, (b, d)| p [a, b, d] }
c.one([4, 5]) { p [_1, _2] }
c.one([4, 5]) { p it }

# the method's own default, and its own keywords
c.default { |a| p a }
c.default { |*a| p a }
c.default(6) { |*a| p a }
c.default_ivar { |*a| p a }
c.keyword { |a, k:| p [a, k] }
c.keyword { |a, k: 5, **o| p [a, k, o] }
