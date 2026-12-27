# A program that gives Proc its own `[]` or `yield`: a class body's
# `lambda { private }[]` runs that method, not the literal, so the word does
# not set the default for the defs after it.

class Proc
  def [](*) = :own
  def yield(*) = :own
end
class A
  lambda { private }[]
  def a = 1
  proc { private }.yield
  def b = 2
  def c = 3
  def d = 4
end
o = A.new
p [o.a, o.b, o.c, o.d]

