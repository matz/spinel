# A clone of a clone keeps the modules that the first clone prepends to its
# singleton class after it is cloned.
require "strscan"
module W; def w = [:w]; def x = [:w, super]; end
module P; def cm = 1; def x = [:p, super]; def y = [:p, super]; end
module Q; def x = [:q, super]; end
module I; def i = :i; def y = [:i]; end
module I2; def i2 = :i2; end
class Scanner < StringScanner; def x = [:cls]; def y = [:cls]; end
class Plain; def x = [:cls]; def y = [:cls]; end
def names(o) = o.singleton_class.ancestors.take_while { |m| m != o.class }.map { |m| m.inspect.start_with?("#<Class:") ? "S" : m.to_s }
def show(label, o)
  p [label, o.x, o.y, %i[cm w i i2 own c2own].select { |n| o.respond_to?(n) }, o.is_a?(P), names(o)]
end
[Scanner.new("abc"), Plain.new].each do |s|
  def s.x = [:s, super]
  s.singleton_class.prepend(W)
  c = s.clone
  c.singleton_class.prepend(P)
  c.singleton_class.include(I)
  def c.own = 1
  c2 = c.clone
  show "c", c
  show "c2", c2
  show "c3", c2.clone
  def c2.c2own = 1
  c2.singleton_class.prepend(Q)
  c2.singleton_class.include(I2)
  show "c2 mod", c2
  show "c3 of mod", c2.clone
  show "c4", c2.clone.clone
  show "c after", c
  show "s", s
  d = c.dup
  p [d.x, d.respond_to?(:cm)]
end
# the first clone takes its own methods before it is cloned again
o = Object.new
def o.x = [:o]
o.singleton_class.prepend(W)
a = o.clone
def a.x = [:a, super]
a.singleton_class.prepend(P)
b = a.clone
p b.x, b.clone.x
