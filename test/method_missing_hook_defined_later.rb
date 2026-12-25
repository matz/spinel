# A method_missing a class body defines after calls that miss is not there
# for the calls that run before it: they raise NoMethodError, and the same
# calls reach the hook once its def ran. Object's hook, through a typed, a
# boxed and a maybe-nil receiver, a send, a block and a self call in a
# method, a variable-like call and a call with a block, with a hook that uses
# its block; a class's own hook, defined before Object's, which another class
# does not reach; and one whose super reaches Object's only once that ran.

class A
  def go2 = self.zz
  def ask = vv
end
class B; def foo = :bf; end
class C; end
def go(o) = o.bar(1)
def g2(o) = o&.baz
def g3(o) = o.send(:qq, 2)
def gc(o) = o.cc(3)
def gb(o) = o.bb(4) { |v| v * 10 }
def gd(o) = o.dd(5)
def tryit
  yield
rescue NameError => e
  [e.class, e.name]
end
x = ARGV.size > 5 ? 1 : A.new
n = ARGV.size > 5 ? A.new : nil
p tryit { go(A.new) }
p tryit { go(x) }
p tryit { g2(n) }
p tryit { g3(A.new) }
p tryit { [A.new, B.new].map { |o| o.bar(3) } }
p tryit { A.new.go2 }
p tryit { A.new.ask }
p tryit { gb(A.new) }

class C
  def method_missing(n, *a) = [:c, n, a]
end
class D
  def method_missing(n, *a, &b) = [:d, super]
end
p gc(C.new)
p tryit { go(A.new) }
p tryit { gd(D.new) }

class Object
  def method_missing(n, *a, &b) = [:obj, n, a, b&.call(a.size)]
end
p go(A.new), go(x), g2(n), g3(A.new)
p [A.new, B.new].map { |o| o.bar(3) }
p A.new.go2, B.new.foo, gc(C.new)
p A.new.ask, gb(A.new), gd(D.new)
