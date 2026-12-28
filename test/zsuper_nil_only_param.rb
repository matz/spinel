# A bare super whose method's parameter is only ever given nil hands the
# parent's Integer or Float parameter its nil.
class A
  def pos(v, k = 2) = p([v, k])
  def kw(v, k: 2) = p([v, k])
  def flt(k = 1.5) = p(k)
  def after(v = 1, w, k: 2) = p([v, w, k])
  def rest(k = 3, *r) = p([k, r])
  def str(k = "a") = p(k)
  def math(k = 4) = p(k.nil? ? :none : k + 1)
end
class B < A
  def pos(v, k) = super
  def kw(v, k:) = super
  def flt(k) = super
  def after(w, k:) = super
  def rest(k, *r) = super
  def str(k) = super
  def math(k) = super
end
b = B.new
b.pos(3, nil)
b.kw(3, k: nil)
b.flt(nil)
b.after(3, k: nil)
b.rest(nil, 1)
b.str(nil)
b.math(nil)
A.new.pos(1); A.new.kw(1); A.new.flt; A.new.math
class C
  attr_reader :k
  def initialize(k = 7) = @k = k
end
class D < C
  def initialize(k) = super
end
p D.new(nil).k, C.new.k
module M
  def pos(v, k) = super
end
class E < A
  include M
  def pos(v, k) = super
end
E.new.pos(5, nil)
