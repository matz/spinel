# Proc reopened through a constant path (`class Object::Proc`), with an
# attribute word that names `yield` and an own `[]`: a class body's
# `lambda { private }[]` and `proc { private }.yield` run those methods, so
# the word does not set the default for the defs after them.

class Object::Proc
  attr_reader :yield
  def [](*) = :own
end
class A
  lambda { private }[]
  def a = 1
  proc { private }.yield
  def b = 2
end
o = A.new
p [o.a, o.b]
