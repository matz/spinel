# A method the program gives Object, called on a value whose class only the run time knows: an instance of a class
# under BasicObject has none of it, and its method_missing takes the call where it has one.
class Object
  def zork = :obj
  def zork=(v)
    $w = v
  end
  def +(o) = [:plus, o]
  def [](i) = [:idx, i]
  def kw(a:, b: 2) = [a, b]
  def opt(a, b = 3) = [a, b]
  def yielder = yield(self.class)
  def zork? = true
end
class B < BasicObject; end
class C < B
  def zork = :c
end
class K; end
def t
  yield
rescue NoMethodError => e
  e.message.sub(/ for .*/, "")
end
def f(v) = v.zork
vals = [1, nil, B.new, C.new, K.new, BasicObject.new]
vals.each do |v|
  p t { v&.zork }
  p t { v.zork = 3 }
  p t { v[4] }
  p t { v.kw(a: 1) }
  p t { v.opt(1) }
  p t { v.opt(*[1, 2]) }
  p t { v.yielder { |k| 7 } }
  p t { v.zork? ? 1 : 2 }
  p t { f(v) }
  x = t { v.zork } if v
  p x
  puts t { v.__send__(:zork) }
end
b = B.new
p t { b.zork }
p t { C.new.zork }
p t { K.new + 1 }
p t { [B.new, K.new].map { |e| e.zork } }

class M < BasicObject
  def method_missing(n, *a) = [:mm, n, a]
end
[1, M.new, B.new].each do |v|
  p t { v.zork }
  p t { v.opt(5) }
  p t { v.kw(a: 1) } unless M === v
end
