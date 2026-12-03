# A bare call no method answers, in a lambda, a proc or a block, raises
# with the self it runs on as the error's receiver, as in a method body.

class P
  def initialize(n) = @n = n
  attr_reader :n

  def show(e) = [e.class, e.name, e.receiver.n, e.receiver.equal?(self), e.message]

  def lam
    f = -> { nothing_a }
    begin; f.call; rescue NameError => e; show(e); end
  end

  def prc
    f = proc { nothing_b }
    begin; f.call; rescue NameError => e; show(e); end
  end

  def blk
    [1].each { begin; nothing_c; rescue NameError => e; return show(e); end }
  end

  def mk = -> { nothing_d }

  def other
    f = mk
    begin; f.call; rescue NameError => e; show(e); end
  end

  def run(f) = f.call

  def nested
    f = -> { -> { nothing_e }.call }
    begin; run(f); rescue NameError => e; show(e); end
  end
end

o = P.new(7)
p o.lam, o.prc, o.blk, o.other, o.nested

# main, and a class method's self
f = -> { nothing_m }
begin
  f.call
rescue NameError => e
  p [e.class, e.name, e.receiver, e.message]
end

class K
  def self.go
    g = proc { nothing_k }
    begin; g.call; rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end
  end
end
p K.go

# a define_method body, an instance_exec block on another object, a lambda
# in a top-level def, and an anonymous class's method
class Q
  define_method(:dm) { nothing_z }
  def go(o) = o.instance_exec { nothing_v }
end
class T; end
begin; Q.new.dm; rescue NameError => e; p [e.name, e.receiver.class, e.message]; end
begin; Q.new.go(T.new); rescue NameError => e; p [e.name, e.receiver.class, e.message]; end
def top_m = -> { nothing_u }.call
begin; top_m; rescue NameError => e; p [e.name, e.receiver, e.message]; end
k = Class.new do
  def m = nothing_x
end
begin; k.new.m; rescue NameError => e; p [e.name, e.receiver.class == k, e.message.sub(/0x\h+/, "X")]; end
