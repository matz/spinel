# what a zip walk must leave to the array of pairs: a walk undone in a closure, nil's own operators, a Complex
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

def m(a)
  z = 1.5
  f = -> { a.zip(a).map { |x, y| x * z } }
  z = a[0]
  f.call
end
t { m([1, 2]) }
def m2(a, b)
  x = nil
  z = 1.5
  f = ->(k) { a.zip(b).map { |y, x| y = 1; (x || z) } }
  z = (3 / a[0])
  f.call(1)
end
t { m2([1, 2], [3]) }
def m3(a)
  z = 1.5
  th = Thread.new { a.zip(a).map { |x, y| x * z } }
  z = a[0]
  th.value.size
end
t { m3([1, 2]) }
def m4(a)
  z = 1.5
  r = [1].map { a.zip(a).map { |x, y| x * z } }
  z = a[0]
  r
end
t { m4([1, 2]) }
define_method(:m5) { |a| a.zip(a).sum { |x, y| x * y } } rescue 0
t { 3.times.map { |k| [k, 1].zip([2, 3]).sum { |x, y| x * y } } }

def a1(a, b) = a.zip(b).map { |x, y| y & 1 }
def a2(a, b) = a.zip(b).map { |x, y| y | 1 }
def a3(a, b) = a.zip(b).map { |x, y| y ^ 1 }
def a4(a, b) = a.zip(b).count { |x, y| y & 1 }
def a5(a, b) = a.zip(b).sum { |x, y| (x ** 0.5) * y }
def a6(a, b) = a.zip(b).sum { |x, y| x ** y }
def a7(a, b) = a.zip(b).map { |x, y| x << y }
def a8(a, b) = a.zip(b).map { |x, y| x % y }
def a9(a, b) = a.zip(b).sum { |x, y| y ^ 2 }
def b1(a, b) = a.zip(b).all? { |x, y| (y <= -1) - y }
def b2(a, b) = a.zip(b).sum { |x, y| (x - y) ** 2 }
def b3(a, b) = a.zip(b).sum { |x, y| (x - y).abs }
def b4(a, b) = a.zip(b).map { |x, y| x / 2 + y % 3 }
t { a1([4, 1, -2], [3, 1]) }
t { a2([4, 1, -2], [3, 1]) }
t { a3([4, 1, -2], [3, 1]) }
t { a4([4, 1, -2], [3, 1]) }
t { a5([4, 9], [1, 1]) }
t { a5([-4, 9], [1, 1]) }
t { a6([-8.0], [1.5]) }
t { a7([1, 2], [0.5]) }
t { a8([2.5, -8.0, 0.0], [2, 3]) }
t { a9([1, 2], [1]) }
t { b1([0.1, 0.2], [7, 8]) }
t { b2([1, 5], [3, 1]) }
t { b2([1, 5], [3]) }
t { b2([1.5, 5], [3, 2]) }
t { b3([1, 5], [3, 1]) }
t { b3([1.5, 5], [3, 1]) }
t { b4([7, 5], [3, 1]) }
t { b4([7, 5], [3]) }

class H
  def z = @a.zip(@b).sum { |x, y| x * y }
  def set = (@a = [1]; @b = [2]; self)
end
m = [[1, 2], [3, 4]]
t { m[5].zip(m[1]).sum { |x, y| x * y } }
t { H.new.z }
t { H.new.set.z }
def go(a, b) = a.zip(b).sum { |x, y| x * y }
t { go(m[5], m[1]) }
t { go(m[0], m[1]) }
t { begin; m[5].zip(m[1]).sum { |x, y| x * y }; rescue NoMethodError => e; [e.name, e.receiver]; end }

class Vec
  attr_reader :v
  def initialize(v) = @v = v
  def *(o) = v.zip(o.v).sum { |x, y| x * y }
  def +(o) = Vec.new(v.zip(o.v).map { |x, y| x + y })
  def map = 1
  def each = v.each { |q| yield q }
end
t { Vec.new([1, 2]) * Vec.new([3, 4]) }
t { (Vec.new([1, 2]) + Vec.new([3, 4])).v }
# a class of the program's named Array keeps its block

module Ns
  class Array
    def initialize(n, &b) = (@b = b)
    def go(k) = @b.call(k)
  end
  def self.m(a, b)
    z = 1.5
    f = Array.new(2) { |i| a.zip(b).map { |x, y| x * z } }
    z = a[0]
    f.go(1)
  end
end
t { Ns.m([1, 2], [3, 4]) }
