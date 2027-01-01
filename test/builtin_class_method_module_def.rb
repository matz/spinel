# A class method of a builtin class calls on self what Module, or Object's singleton, defines.
class Module
  def hi(a) = [self, a]
  private def low(a) = [:low, self, a]
end
class Object
  def self.obj(a) = [:obj, self, a]
end
class String
  def self.t(x)
    return self.hi(x) if x > 3
    y = [hi(x), obj(x)]
    y << [1].map { |q| q }
  end
end
class Hash
  def self.t(x) = hi(x)
end
class MyHash < Hash; end
module Comparable
  def self.t(x) = [hi(x)]
end
class Integer
  def self.hi(a) = [:mine, a]
  def self.t(x) = hi(x)
end
p String.t(1), String.t(5), Comparable.t(3), Integer.t(4)
