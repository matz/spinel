# define_method with a Proc value the run holds (a constant, a variable, a
# call's result) passes the method's arguments to the Proc as they are: a
# String, a Symbol or a Float argument is not read as an Integer.
class FromConstant
  BODY = proc { |t| t }
  define_method(:same, &BODY)
  PAIR = proc { |a, b| [a, b] }
  define_method(:pair, PAIR)
  REP = ->(s, n = 2) { s * n }
  define_method(:rep, &REP)
  INC = proc { |t| t + 1 }
  define_method(:inc, &INC)
  REST = proc { |t, *r, k: 0, &b| [t, r, k, b ? b.call(t) : nil] }
  define_method(:rest, &REST)
  SELF = proc { |t| "#{t} on #{self.class}" }
  define_singleton_method(:on, &SELF)
end
o = FromConstant.new
p o.same("str")
p o.same(:sym)
p o.same(1.5)
p o.pair("a", [1, 2])
p o.pair(nil, {k: 1})
p o.rep("ab")
p o.rep([1], 3)
p o.inc(41)
p o.inc(1.5)
p o.rest("a", "b", k: 2) { |x| x * 2 }
p o.rest(:s)
p FromConstant.on("x")

module Fmt
  def self.wrap = proc { |x| "<#{x}>" }
end
$glob = proc { |t| "g:#{t}" }
class FromVariables
  @@cv = proc { |x, y = "d"| [x, y] }
  define_method(:cv, &@@cv)
  @iv = proc { |t| t.inspect }
  define_method(:iv, &@iv)
  define_method(:glob, &$glob)
  define_method(:wrap, &Fmt.wrap)
end
v = FromVariables.new
p v.cv("s")
p v.cv(:a, :b)
p v.iv([1, "a"])
p v.glob("s")
p v.wrap(3)
p v.wrap("s")

# ...through a chain of variables, a local among them
$p0 = proc { |x| "chain:#{x}" }
$p1 = $p0; $p2 = $p1; $p3 = $p2; $p4 = $p3; $p5 = $p4
class FromChain
  define_method(:chain, &$p5)
  @a = proc { |x| [x] }
  @b = @a
  @a = @b
  define_method(:cycle, &@a)
  @pr = proc { |x| x.to_s }
  pr = @pr
  define_method(:local, &pr)
end
c = FromChain.new
p c.chain("s")
p c.cycle("s")
p c.local(:sym)
