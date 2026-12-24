# `self.m(x)` in a class body binds that class's method of the name.
class A
  def self.reg(x) = p(x)
  self.reg :a
end
class B
  def self.reg(x) = p(x)
  self.reg 2
  self.reg "two"
end
class C
  def self.reg(x) = p(x)
end
C.reg 3

class Base
  def self.reg(x) = p([name, x])
end
class Sub < Base
  self.reg 4.5
end
class Own < Base
  def self.reg(x) = p([:own, x])
  self.reg [5]
end

module M
  def self.reg(x) = p(x)
  self.reg nil
end

module Words
  def word(x) = p([name, x])
end
class E
  extend Words
  self.word "e"
end

class R
  def self.reg(x) = p([1, x])
  self.reg 6
  def self.reg(x) = p([2, x])
  self.reg "six"
end

S = Struct.new(:a) do
  def self.reg(x) = p(x)
  self.reg 7
end

C.class_eval { self.reg :c }
[A, B].each { |k| k.reg({ k: 1 }) }
