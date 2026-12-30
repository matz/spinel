# A module that a later statement prepends to a class's singleton: a call in a
# method that runs before the prepend and again after it gets the class's own
# answer first, an inherited method, a NoMethodError or none, and the module's
# from then on.
class Base
  def self.go(a) = [:base, a]
end
class A < Base
  def self.own(a) = [:own, a]
end
class B < A; end
class C < Base; end
class D < Base; end
class Miss; end
module M
  def go(a) = [:mod, name, super]
  def own(a) = [:mown, name, defined?(super) ? super : a]
  def fresh(a) = [:fresh, name, a]
end
module Ghost
  def method_missing(n, *a) = [:ghost, name, n, a]
  def respond_to_missing?(n, p = false) = true
end
def pick(i) = [Base, A, B, C, D, Miss][i]
def try
  yield
rescue NoMethodError
  :none
end
def show
  p try { A.go(1) }, try { A.own(2) }, try { A.fresh(3) }, try { B.fresh(4) }
  p (0..4).map { |i| try { pick(i).go(i) } }
  p (0..4).map { |i| try { pick(i).own(i) } }
  p (0..4).map { |i| try { pick(i).fresh(i) } }
  p try { Miss.zork(5) }, try { pick(5).zork(6) }
end

show
class << A
  prepend M
end
show
class C
  class << self
    prepend M
  end
end
D.singleton_class.prepend(M)
class << Miss
  prepend Ghost
end
show
