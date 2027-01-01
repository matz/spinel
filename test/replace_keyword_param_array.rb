# `replace` through a keyword or a block parameter stores elements of another
# class into the caller's Array.
def by_kw(a:) = a.replace([3])
x1 = [1.5]
by_kw(a: x1)
p x1

def with_nil(a:) = a.replace([nil, 3])
x2 = [1.5, 2.5]
with_nil(a: x2)
p x2, x2[0], x2[1]

def inner(a:) = a.replace([3])
def relay(b:) = inner(a: b)
x3 = [1.5]
relay(b: x3)
p x3

def dflt(a: [1.5]) = a.replace([3])
p dflt
x4 = [2.5]
dflt(a: x4)
p x4

def from(a:, b:) = a.replace(b)
x5 = [1.5]
from(a: x5, b: [3, 4])
p x5, x5.sum

def strs(a:) = a.replace(["s"])
x6 = [1]
strs(a: x6)
p x6

def after_rest(*r, a:) = a.replace(r)
x7 = [1.5]
after_rest(3, a: x7)
p x7

class Base
  def f(a:) = a.replace([3])
end
class Sub < Base
  def f(a:) = super
end
x8 = [1.5]
Sub.new.f(a: x8)
p x8

l = ->(a) { a.replace([3]) }
x9 = [1.5]
l.(x9)
p x9

def yielder(a:) = yield(a)
x10 = [1.5]
yielder(a: x10) { |q| q.replace([3]) }
p x10

# elements of the same class
def same(a:) = a.replace([1.5])
x11 = [2.5]
same(a: x11)
p x11, x11.sum
