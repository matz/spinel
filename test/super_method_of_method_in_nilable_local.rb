# super_method on a Method (or a class method's) held in a local that may
# also be nil answers the parent's Method; on nil, NoMethodError.
class Par
  def f = 1
  def self.make(s) = "par #{s}"
end
class Child < Par
  def f = 2
  def self.make(s) = "child #{s}"
end
k = Child.new.method(:f)
k = nil if ARGV.size > 99
p k.super_method.call
m = Child.method(:make)
m = nil if ARGV.size > 99
p m.super_method.call("x")
z = nil
z = Child.new.method(:f) if ARGV.size > 99
begin
  z.super_method
rescue NoMethodError => e
  p e.message
end
