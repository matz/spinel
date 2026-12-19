# define_singleton_method with a Proc or a Method value for its body, on
# another receiver than self (a module, a constant path, an object in a
# local or an ivar) at the top level or in a class body: the method takes
# the Proc's parameters and runs it with the receiver as self, or runs the
# Method on the receiver it was made on. A local Proc written more than
# once is taken as well.
module A; module B; end; end
la = ->(x, y = 2) { "la #{x} #{y} #{self}" }
A::B.define_singleton_method(:m, &la)
p A::B.m(1), A::B.m(1, 3)
begin; A::B.m; rescue ArgumentError => e; puts "ArgumentError #{e.message}"; end
pr = proc { |x, y| "pr #{x.inspect} #{y.inspect}" }
A::B.define_singleton_method(:n, pr)
p A::B.n(1, 2)
begin; A::B.n(1); rescue ArgumentError => e; puts "ArgumentError #{e.message}"; end

class Foo
  def initialize(v) = @v = v
  def to_s = "Foo(#{@v})"
end
o = Foo.new(1)
@o = Foo.new(2)
kp = proc { |a, k: 0, &b| "#{self} #{a} #{k} #{b ? b.call : '-'}" }
o.define_singleton_method(:hi, &kp)
@o.define_singleton_method(:hi, &kp)
p o.hi(1), o.hi(2, k: 3), o.hi(4) { "blk" }
p @o.hi(5)
p Foo.new(3).respond_to?(:hi)

module Cfg
  @level = 7
end
reader = proc { @level }
Cfg.define_singleton_method(:level, &reader)
p Cfg.level
class Holder
  hp = proc { |s| "held #{s} #{self}" }
  Cfg.define_singleton_method(:held, &hp)
end
p Cfg.held("x")

def greet(n, punct: "!") = "hi #{n}#{punct} #{yield if block_given?}"
module G; end
G.define_singleton_method(:greet, &method(:greet))
p G.greet("a")
p G.greet("b", punct: "?") { "blk" }
plus = 5.method(:+)
G.define_singleton_method(:plus5, &plus)
p G.plus5(3)

module Clip
  def self.write(t) = "real #{t} #{self}"
end
orig = Clip.method(:write)
Clip.define_singleton_method(:write) { |s| "stub #{s}" }
p Clip.write("a")
Clip.define_singleton_method(:write, &orig)
p Clip.write("b")

# a local written with Proc literals more than once holds the one written
# last before the call, which the method keeps
module Re
  rp = proc { |x| "one #{x}" }
  rp = proc { |x| "two #{x} #{self}" }
  define_singleton_method(:a, &rp)
  [1].each { rp = proc { |x| "three #{x}" } }
  define_singleton_method(:b, &rp)
end
p Re.a(1), Re.b(2)
lp = proc { 1 }
Re.define_singleton_method(:c, &lp)
lp = proc { 2 }
p Re.c, lp.call

# ...but one written only under a condition may hold nil, which a `&`
# hands on as no block at all
cp = proc { |x| x } if ARGV.size > 5
begin
  Re.define_singleton_method(:d, &cp)
  p Re.d(1)
rescue ArgumentError
  puts "ArgumentError"
end

# a Proc literal on an object in a variable, and a Method a safe
# navigation may not make, which `&` hands on as no block when it is nil
lo = Foo.new(4)
lo.define_singleton_method(:lit, proc { |x| "lit #{x} #{self}" })
lo.define_singleton_method(:lam, &->(x) { "lam #{x}" })
p lo.lit(1), lo.lam(2)
maybe = ARGV.size > 5 ? Clip : nil
begin
  Re.define_singleton_method(:e, &maybe&.method(:write))
  p Re.e(1)
rescue ArgumentError
  puts "ArgumentError"
end
