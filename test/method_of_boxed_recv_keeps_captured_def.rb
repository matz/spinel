# A Method taken from a boxed receiver keeps the body its class has where
# it was taken: a later def or prepend of the name does not change it.
class V
  def speak = "old"
end
class W
  def speak = "w"
end
class U < V
end
module L
  def speak = "L " + super
end
a = [V.new, W.new, "s", U.new]
ms = a.first(2).map { |o| o.method(:speak) } + [a[3].method(:speak)]
m = a[0].method(:speak)
mw = a[1].method(:speak)
mu = a[3].method(:speak)
class V
  def speak = "new"
end
class W
  prepend L
end
p m.call, mw.call, mu.call
p ms.map(&:call)
p a[0].method(:speak).call, a[1].method(:speak).call, a[3].method(:speak).call
class D
  def speak = "d"
end
module DL
  def speak = "L " + super
end
k = [D.new, "s"][0].method(:speak)
class D
  prepend DL
end
p k.call
p [D.new, "s"][0].method(:speak).call
