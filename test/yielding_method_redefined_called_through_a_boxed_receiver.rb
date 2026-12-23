# A yielding method called on a receiver held as a boxed value (a class
# read out of an Array, a parameter), before and after the method is
# defined again: each call runs the definition current when it is made.
class Conn
  def self.open(name)
    yield "first #{name}"
  end
end

def label(klass, name) = klass.open(name) { |c| c }
p label([Conn, 3][0], "a")

class Conn
  def self.open(name)
    yield "second #{name}"
  end
end
p label([Conn, 3][0], "b")

module M
  def self.m(a) = yield(a, 1)
end
class Base
  def run(x) = yield("base1 #{x}")
  def self.mk(x) = yield("mk1 #{x}")
end
class Sub < Base
end
def via(o, x) = o.run(x) { |s| s.upcase }
def viab(o, x, &b) = o.run(x, &b)
def nob(o, x) = (o.run(x) rescue $!.class)
def brk(o, x) = o.run(x) { |s| break "broke #{s}" }
def cm(k, x) = k.mk(x) { |s| s * 2 }
def mm(k, x) = k.m(x) { |a, b| [a, b] }
objs = [Base.new, Sub.new, 3]
p via(objs[0], "a"), via(objs[1], "a"), viab(objs[1], "a") { |s| s.size }, nob(objs[0], 1), brk(objs[1], "q"), cm([Sub, 1][0], "c"), mm([M, 1][0], 5)
class Base
  def run(x) = yield("base2 #{x}")
  def self.mk(x) = yield("mk2 #{x}")
end
module M
  def self.m(a) = yield(a, 2)
end
p via(objs[0], "a"), via(objs[1], "a"), viab(objs[1], "a") { |s| s.size }, nob(objs[0], 1), brk(objs[1], "q"), cm([Sub, 1][0], "c"), mm([M, 1][0], 5)
class Sub
  def run(x)
    super(x) { |s| yield "sub(#{s})" }
  end
end
p via(objs[0], "a"), via(objs[1], "a"), viab(objs[1], "a") { |s| s.size }, brk(objs[1], "q")
class Base
  def run(x) = block_given? ? yield("base3 #{x}") : "nob3"
end
p via(objs[0], "a"), via(objs[1], "a"), nob(objs[0], 1), nob(objs[1], 2), brk(objs[0], "q")
