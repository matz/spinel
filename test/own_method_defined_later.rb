# Object#method answers until a later body of the class defines its own.
class A
  def hey(x) = x * 2
  def self.hey(x) = x * 3
  def m(n) = method(n)
  def self.m(n) = method(n)
end
class C
  def self.hey(x) = x * 5
end
def show(m, x) = p(m.is_a?(Method) ? m.call(x) : m)
def const = show(A.method(:hey), 4)
def lit(k) = show(k.method(:hey), 4)
def dyn(k, n) = k.method(n)
a = A.new
p a.method(:hey).call(4), a.m(:hey).call(4), A.m(:hey).call(4)
const
lit(A); lit(C); lit(a)
p dyn(A, :hey).call(1), dyn(a, :hey).call(1), dyn("abc", :size).call
class A
  def method(n) = "i#{n}"
  def self.method(n) = "c#{n}"
end
p a.method(:hey), a.m(:hey), A.m(:hey)
const
lit(A); lit(C); lit(a)
p dyn(A, :hey), dyn(a, :hey), dyn("abc", :size).call

class P
  def go = 1
end
class K < P
end
k = K.new
p k.method(:go).call, P.new.method(:go).call
class P
  def method(n) = "P#{n}"
end
p k.method(:go), P.new.method(:go)
class K
  def method(n) = "K#{super}"
end
p k.method(:go), P.new.method(:go)
