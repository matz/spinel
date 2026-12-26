# A visibility word in a lambda or proc that a class body calls at once sets
# the default for the defs after it: also with `[]`, `.yield` and `.()`, and
# where the call's value is read and the literal ends in an Integer, Symbol,
# nil, true or false after the word.

class A
  lambda { private }[]
  def a = 1
end
class B
  proc { private }.yield
  def b = 1
end
class C
  -> { private }.()
  def c = 1
end
class D
  z = -> { private; 5 }.call
  def d = 1
  P = z
end
class E
  y = [-> { private; :s }[]]
  def e = 1
  public
  def e2 = 2
  Q = y
end
class F
  w = -> { protected; true }.call
  def f = 1
end
class G
  q = -> { private; nil }[]
  def g = 1
end
class H
  -> { private; 1 }.call
  def h = 1
end
class I
  v = -> { public; 3 }.call
  def i = 1
end
class J
  private
  v = -> { public; 3 }[]
  def j = 1
end
[[A, :a], [B, :b], [C, :c], [D, :d], [E, :e], [E, :e2], [F, :f], [G, :g], [H, :h], [I, :i], [J, :j]].each do |k, m|
  p [m, (k.new.public_send(m) rescue $!.class)]
end
p D::P, E::Q
