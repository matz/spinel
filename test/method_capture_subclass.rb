# A `method(:sym)` made in a superclass's method looks sym up from the
# receiver's class at run time, as CRuby's does: a subclass's override, and a
# method only subclasses define, are the ones bound for their instances.

class Base
  def initialize
    @table = { "a" => :base_cmd, "b" => :sub_cmd }
  end

  def add(k, sym) = @table[k] = sym

  # a computed name, the way a key dispatcher finds its handler
  def dispatch(k)
    sym = @table[k]
    return puts("no #{sym}") unless respond_to?(sym, true)

    method(sym).call(k)
  end

  def lit = method(:greet)
  def lit_self = self.method(:greet)
  def only_sub = method(:sub_cmd)
  def in_block = [1].map { method(:greet) }.first

  def greet(x) = "base #{x}"

  private def base_cmd(key) = puts("base_cmd #{key}")
end

class Sub < Base
  def greet(x) = "sub #{x.inspect}"

  private def sub_cmd(key) = puts("sub_cmd #{key}")
  private def later_cmd(key, arg: 1) = puts("later_cmd #{key} #{arg}")
end

class Deep < Sub
  def greet(x) = "deep #{x}"
end

class Leaf < Sub; end
class Plain < Base; end

s = Sub.new
s.add("c", :later_cmd)
%w[a b c].each { |k| s.dispatch(k) }
Plain.new.dispatch("b")

[Base.new, Sub.new, Deep.new, Leaf.new, Plain.new].each do |o|
  m = o.lit
  puts "#{o.class}: #{m.call('s')} #{m.call(3)} #{o.lit_self.call(1)} owner=#{m.owner} arity=#{m.arity} name=#{m.name}"
  puts "  in a block: #{o.in_block.call(:k)}"
  begin
    puts "  only_sub: #{o.only_sub.owner}"
  rescue NameError => e
    puts "  only_sub: #{e.class}"
  end
end

# a local holding an object of the program's
def capture_on(obj) = obj.method(:greet)

o = Base.new
o = Deep.new if ARGV.empty?
puts o.method(:greet).call(7)
puts capture_on(Sub.new).call(8)

# an override whose parameters, return type or block differ from the
# superclass method's: the call binds the subclass method's own parameters
class Sig
  def run = method(:f).call(1)
  def held = (m = method(:f); [m.call(5), m.arity, m.owner])
  def f(x) = x
  def g(x) = x * 2
  def rg = method(:g).call(3)
  def k(a) = a
  def rk = method(:k).call(4)
  def y(v) = yield(v)
  def blk = method(:y).call(2) { |v| v + 100 }
end
class SigSub < Sig
  def f(x, y = 2) = x + y
  def g(x) = "s#{x}"
  def k(a, mul: 10) = a * mul
  def y(v) = yield(v) * 2
end
[Sig.new, SigSub.new].each { |o| p [o.run, o.held, o.rg, o.rk, o.blk] }

# public_method still refuses a private method, the subclass's included
class Vis
  def go = public_method(:pf)
  private def pf = 1
end
class VisSub < Vis
  private def pf = 2
end
[Vis.new, VisSub.new].each do |o|
  begin
    p o.go.call
  rescue NameError => e
    p e.class
  end
end

# the readers of such a Method go by the method it holds; capturing runs no
# part of the method's body
def probe(log) = (log << "body"; true)
class Rd
  def f(x, log = []) = (x if probe(log))
  def cap = method(:f)
  def ub = method(:f).unbind
  def rebound = method(:f).unbind.bind(self)
  def bind_to(o) = method(:f).unbind.bind(o)
  def sup = method(:f).super_method
  def maybe(flag)
    m = method(:f) if flag
    m.owner
  end
end
class RdSub < Rd
  def f(x, y = 1) = x + y
end
class RdTop
  def g = 0
end
class RdMid < RdTop
  def g = 1
  def sup = method(:g).super_method
end
class RdLow < RdMid
  def g = 2
end
[Rd.new, RdSub.new].each do |o|
  m = o.cap
  u = o.ub
  r = o.rebound
  s = o.sup
  p [o.class, m.owner, m.arity, m.parameters, u.owner, u.parameters, r.owner, r.call(7), s && [s.owner, s.call(1)]]
  begin
    o.maybe(false)
  rescue NoMethodError
    puts "NoMethodError"
  end
end
begin
  RdSub.new.bind_to(Rd.new)
rescue TypeError => e
  p e.message
end
p Rd.new.bind_to(RdSub.new).owner
[RdMid.new, RdLow.new].each { |o| s = o.sup; p [o.class, s.owner, s.call] }

# a super_method's parent whose parameters differ, super_method on a Method
# a local may leave nil, and a subclass's attr_reader
class SmTop
  def g(a, b = 10) = a + b
end
class SmMid < SmTop
  def g(a) = "mid#{a}"
  def sup = method(:g).super_method
  def sm(flag)
    m = method(:g) if flag
    m.super_method
  end
end
class SmLow < SmMid
  def g(a) = a * 3
end
[SmMid.new, SmLow.new].each do |o|
  s = o.sup
  p [s.owner, s.call(1), s.arity, o.sm(true).owner]
  begin
    o.sm(false)
  rescue NoMethodError
    puts "NoMethodError"
  end
end
class Acc
  def x = 1
  def run = method(:x).call
end
class AccSub < Acc
  attr_reader :x
  def initialize = @x = 2
end
p [AccSub.new.run, Acc.new.run]

# an override nothing else calls, read through each reader; an unbind's
# UnboundMethod names the method it holds
class Unc
  def f = 0
  def o = method(:f).owner
  def b2(x) = method(:f).unbind.bind(x).owner
  def sm = method(:f).super_method
  def where = method(:f).source_location[1]
  def ui = method(:f).unbind.inspect.sub(/ \S+:\d+>/, ">")
end
class UncSub < Unc
  def f = 1
end
p [UncSub.new.o, UncSub.new.b2(UncSub.new), UncSub.new.sm.owner, UncSub.new.where > 0, Unc.new.sm]
puts Unc.new.ui, UncSub.new.ui

# bind to a boxed object: an instance of the held method's class binds,
# another raises TypeError
class Bx
  def f = 1
  def bind_to(o) = method(:f).unbind.bind(o)
end
class BxSub < Bx
  def f = 2
end
os = [BxSub.new, Bx.new]
p Bx.new.bind_to(os[0]).call
begin
  BxSub.new.bind_to(os[1])
rescue TypeError => e
  p e.message
end
