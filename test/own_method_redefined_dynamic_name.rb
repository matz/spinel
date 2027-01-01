# A program's own `method` (and `public_method`), defined again later and
# called with a name the run time gives, runs the definition in force.
class A
  def method(n) = [n]
  def public_method(n) = [:public, n]
  def m(n) = method(n)
  def s(n) = self.method(n)
  def q(n) = public_method(n)
end
def g(k, n) = k.method(n)
def show(n) = p(A.new.m(n), A.new.s(n), A.new.q(n), g(A.new, n))
show(:hey)
class A
  def method(n) = [n, n]
  def public_method(n) = [:again, n]
end
show(:hey)
show("ho")

class B
  def method(n) = super
  def self.method(n) = super
  def hey(x) = x * 2
  def self.hey(x) = x * 3
  def m(n) = method(n)
  def self.m(n) = method(n)
end
p B.new.m(:hey).call(4), B.m(:hey).call(4)
class B
  def method(n) = "i#{n}"
  def self.method(n) = "c#{n}"
end
p B.new.m(:hey), B.m(:hey)
