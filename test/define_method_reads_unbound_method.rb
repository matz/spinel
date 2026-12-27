# A define_method block that reads a local around it holding an
# instance_method: bind and bind_call find the method the local holds.
class Calc
  def sq(x) = x * x
  sq = instance_method(:sq)
  define_method(:sq) { |x| sq.bind(self).call(x) + 1 }

  def opts(a, b = 2, *r, k: 0, **o) = [a, b, r, k, o]
  opts = instance_method(:opts)
  define_method(:opts) { |*a, **k| [:w, opts.bind(self).call(*a, **k)] }
  define_method(:dot) { |x| opts.bind(self).(x, k: 5) }
  define_method(:index) { |x| opts.bind(self)[x, 9] }

  def each2(n) = yield(n, n + 1)
  each2 = instance_method(:each2)
  define_method(:each2) { |n, &b| each2.bind(self).call(n * 10, &b) }
end
c = Calc.new
p c.sq(3), c.opts(1), c.opts(1, 3, 4, k: 7, z: 1), c.dot(1), c.index(1)
c.each2(2) { |a, b| p [a, b] }

# a method of the class above, and the one the class had
class Named
  def name = "named"
end
class Tag < Named
  def initialize(t) = @t = t
  def name = "tag #{@t}"
  up = Named.instance_method(:name)
  define_method(:up) { up.bind(self).call }
  own = instance_method(:name)
  define_method(:name) { "<" + own.bind(self).call + ">" }
end
p Tag.new(1).up, Tag.new(2).name

# self is no instance of the class
begin
  held = Named.instance_method(:name)
  held.bind(self).call
rescue TypeError => e
  puts e.message
end

# the bound Method kept, handed out, and the UnboundMethod's own readers
class Keep
  def sq(x) = x * x
  def each2(n) = yield(n, n + 1)
  um = instance_method(:sq)
  e = instance_method(:each2)
  define_method(:twice) { |x| m = um.bind(self); m.call(x) * 2 }
  define_method(:info) { [um.name, um.arity, um.owner] }
  define_method(:bound) { um.bind(self) }
  define_method(:pairs) { |n| r = []; e.bind(self).call(n) { |a, b| r << a + b }; r }
end
k = Keep.new
p k.twice(3), k.info, k.bound.call(5), k.pairs(4)

# a builtin's method
class Plain
  s = Kernel.instance_method(:to_s)
  define_method(:short) { s.bind_call(self).class }
  r = Kernel.instance_method(:respond_to?)
  define_method(:has?) { |n| r.bind_call(self, n) }
  define_method(:respond_to?) { |n, all = false| n == :magic || r.bind_call(self, n, all) }
end
o = Plain.new
p o.short, o.has?(:zork), o.has?(:short), o.respond_to?(:magic), o.respond_to?(:zork)

# two methods in the local: the last write's, though another local names it
class Two
  def one(x) = "one #{x}"
  def two(x) = [:two, x]
  x = instance_method(:two)
  p x.bind_call(new, 0)
  g = instance_method(:one)
  g = x if ARGV.empty?
  define_method(:run) { |v| g.bind_call(self, v) }
end
p Two.new.run(1)

# a module's method that calls super, bound before the block and in it
module Added
  def f(x) = super(x) + 10
end
class Base
  def f(x) = x * 2
end
class Host < Base
  include Added
end
class Runner
  plain = Added.instance_method(:f)
  saved = plain.bind(Host.new)
  define_method(:run) { |x| saved.call(x) }
  define_method(:bound_here) { |x| plain.bind_call(Host.new, x) }
end
p Runner.new.run(3), Runner.new.bound_here(4)

# a local whose write did not run is nil
class Unset
  def f(x) = x + 1
  saved = instance_method(:f) unless ARGV.empty?
  given = instance_method(:f) if ARGV.empty?
  define_method(:by_bind) { |x| saved.bind(self).call(x) }
  define_method(:by_bind_call) { |x| saved.bind_call(self, x) }
  define_method(:run) { |x| given.bind_call(self, x) }
end
[:by_bind, :by_bind_call].each do |m|
  p Unset.new.send(m, 1)
rescue NoMethodError => e
  puts e.message
end
p Unset.new.run(1)
