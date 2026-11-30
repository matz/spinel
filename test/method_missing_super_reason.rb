# A method_missing's super into BasicObject#method_missing raises the error
# for the call that ran the hook: NameError for a variable-like call, the
# super's own message for a super no method answers, NoMethodError for any
# other. The call leaves its reason as CRuby's dispatch does: the last one
# set, per fiber and thread.
def show(&b) = p((b.call rescue [$!.class, $!.message]))

class K
  def method_missing(n, *a) = n == :zz ? [:zz, a] : super
  def bare = lo
  def parens = lo()
  def dotted = self.lo
  def answered = zz
  def nested = foo(zork)
  def made = mk.lo
  def mk = zz
end
k = K.new
show { k.bare }
show { k.parens }
show { k.dotted }
show { k.answered }
show { k.lo(1) }
show { k.nested }
show { k.send(:lo) }
show { k.public_send(:lo, 2) }
begin; k.bare; rescue NameError => e; p [e.class, e.name, e.receiver.class]; end
begin; k.parens; rescue NameError => e; p [e.class, e.name, e.args]; end

# the reason a nested call sets is the one the outer super reads
class N
  def method_missing(n, *a)
    (zork2() rescue nil) if n == :lo
    (zork rescue nil) if n == :hi
    super
  end
  def a = lo
  def b = hi()
end
show { N.new.a }
show { N.new.b }

# a hook that runs another object's hook
class B
  def method_missing(n, *a) = n == :q ? 7 : super
end
class A
  def method_missing(n, *a)
    v = B.new.q
    return v if n == :x
    super
  end
  def bare = foo
  def x2 = x
end
show { A.new.x2 }
show { A.new.bare }

# a super no method answers
class L < K
  def foo(x) = super
  def bar = super()
end
show { L.new.foo(3) }
show { L.new.bar }
begin; L.new.foo(4); rescue NoMethodError => e; p [e.name, e.args]; end

# behind an include only the run time decides
module P; def lo = :p; end
class G
  include P if ARGV.size > 3
  def pbare = lo
  def method_missing(n, *a) = n == :zz ? [:g, n] : super
end
show { G.new.pbare }
show { G.new.zz }

# per fiber
class F
  def method_missing(n, *a)
    Fiber.yield if n == :lo
    super
  end
  def bare = lo
  def parens = zork()
end
f = Fiber.new { show { F.new.bare }; :done }
f.resume
show { F.new.parens }
p f.resume

# per thread
IQ = Queue.new
OQ = Queue.new
class T
  def method_missing(n, *a)
    if n == :lo
      OQ << 1
      IQ.pop
    end
    super
  end
  def bare = lo
  def parens = zork()
end
th = Thread.new { begin; T.new.bare; rescue NameError => e; [e.class, e.message]; end }
OQ.pop
show { T.new.parens }
IQ << 1
p th.value

# a hook a send, a boxed receiver or a Hash value reaches reads the reason of
# that dispatch, not one an earlier bare call into another hook left
class V
  def method_missing(n, *a) = [:v, n]
  def setv = vv
end
v = V.new
nm = ARGV.size > 5 ? :q : :lo
show { v.setv; k.send(nm) }
show { v.setv; k.public_send(nm, 1) }
show { v.setv; k.__send__(nm) }
show { v.setv; k.send(:lo) }
show { v.setv; k.lo(1) }
objs = [k, 1, "s"]
show { v.setv; objs[ARGV.size].lo }
h = { a: k }
show { v.setv; h[:a].lo }
show { v.setv; k.method(:lo).call }

# an explicit call of a hook, or a send of method_missing, is no dispatch: the
# hook keeps the reason that is set
class X
  def method_missing(n, *a) = n == :zz ? [:zz, a] : super
  def setv = zz
end
x = X.new
show { x.setv; x.method_missing(:lo) }
show { x.setv; x.send(:method_missing, :lo) }
show { x.method_missing(:zz, 1) }
