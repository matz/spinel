# spinel: int64
# A visibility word in a lambda or a Proc called through a container, a local or a constant of the class body
# sets the default for the defs after the call
class H1
  { k: -> { private }, j: nil }[:k].call
  def e = 4
end
p H1.public_method_defined?(:e)
class A0
  h = { k: -> { private } }
  h[:k] = -> { 1 }
  h[:k].call
  def e = 4
end
class B
  l = -> { private }
  l = -> { 1 } if A0
  l.call
  def e = 4
end
class C1
  l = -> { private }
  [1].each { |l| l }
  def e = 4
  l.call
  def f = 4
  public
  def g = 4
end
class D
  l = -> { private }
  class In
    l = -> { protected }
    l.call
    def e = 1
  end
  def e = 4
end
class E1
  V = -> { private; protected }
  x = V.call
  def e = 4
  W = [V, 1]
  W[0].call
  def f = 4
end
class F1
  l = -> { n = 0; private; n }
  p(l.call)
  def e = 4
end
class G1
  a = [-> { private }, -> { public }]
  a[0].call
  def e = 1
  [a[0].call, a[1].call]
  def f = 1
  a.last.call; a.first.call
  def g = 1
end
p [A0, B, C1, D, D::In, E1, F1, G1].map { |k| [k.public_instance_methods(false).sort, k.protected_instance_methods(false).sort, k.private_instance_methods(false).sort] }
begin; G1.new.g; rescue NoMethodError => e; puts e.message; end
class H2
  { k: -> { private }, j: -> { 1 } }[:j].call
  def e = 4
  { k: proc { protected } }.fetch(:k).()
  def f = 4
  [-> { private }, nil].first.call
  def g = 4
end
p H2.public_instance_methods(false), H2.protected_instance_methods(false), H2.private_instance_methods(false)
# (a word that comes after the lambda's, a call that does not run, a literal changed since)
class I1
  l = -> { private }
  l.call.tap { public }
  def e = 1
  l.call.tap { }
  def f = 1
  public
  nil&.unused(l.call)
  def g = 1
  [l.call, 1].each { public }
  def h = 1
end
class I2
  a = [[-> { private }]]
  a[0][0] = -> { public }
  a[0][0].call
  def e = 1
  b = [[-> { private }], 2]
  b[0][0].call
  def f = 1
end
class I3
  { 9223372036854775808 => -> { private }, 9223372036854775809 => -> { public } }[9223372036854775808].call
  def e = 1
end
class I4
  l = -> { private }
  q = proc { public }
  l.call.tap(&q)
  def e = 1
end
p [I1, I2, I3, I4].map { |k| [k.public_instance_methods(false).sort, k.private_instance_methods(false).sort] }
class I5
  { 9223372036854775808 => -> { private }, 9223372036854775809 => -> { public } }[9223372036854775809].call
  def e = 1
end
# (`&nil` passes no block)
class J1
  l = -> { private }
  l.call.to_s(&nil)
  def e = 1
end
class J2
  l = -> { protected }
  l.call(&nil)
  def e = 1
end
class J3
  -> { private }.call(&nil)
  def e = 1
end
class J5
  l = -> { private }
  l.call(&(nil))
  def e = 1
end
# (an argument that does not run)
class J6
  nil&.unused(-> { private }.call(&nil))
  def e = 1
end
# (a constant with another name is written by a call)
class J4
  L = -> { private }
  L.call
  def e = 1
end
Object.const_set(:Unrelated, 1)
p [I5, J1, J2, J3, J4, J5, J6].map { |k| [k.public_instance_methods(false), k.protected_instance_methods(false), k.private_instance_methods(false)] }
