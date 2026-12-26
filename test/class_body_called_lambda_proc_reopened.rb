# A program that gives Proc its own `[]`, `yield` or `call`: a class body's
# `lambda { private }[]` runs that method, not the literal, so the word does
# not set the default for the defs after it.

class Proc
  def [](*) = :own
  def yield(*) = :own
  def call(*) = :own
end
class A
  lambda { private }[]
  def a = 1
  proc { private }.yield
  def b = 2
  -> { private }.call
  def c = 3
  l = -> { private }
  l.call
  def d = 4
end
o = A.new
p [o.a, o.b, o.c, o.d]

