# A computed public_send on self, in a method every object has, keeps an arm
# for a builtin's method that may answer an Integer or nil (Range#begin).
# Where self has no such method the arm raises
# NoMethodError, and the value it stands in for is the nil of the slot that
# holds the Integer or nil: a plain 0 there did not compile.

class Object
  def t(*args) = public_send(*args)
  def u(n) = public_send(n, 0)
end

def show
  p yield
rescue NoMethodError => e
  p e.class
end

names = [:begin, :succ]
show { 5.t(names[1]) }
show { 5.t(names[0], 0) }
show { "ab".t(:center, 4) }
show { 5.u(names[0]) }
show { 5.u([:pow, :x][0]) }
