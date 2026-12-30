# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Object is not supported
# A singleton method's `super` starts at the object's class, and past its
# builtin superclass finds no `!=` of Object's (CRuby prints :hit).
class Object
  def !=(o) = :hit
end
class K < Array
end
a = K.new([1])
def a.!=(o) = super
p(a != [1])
