# Method#super_method of a Method captured by a name the run gives.
module M
  def greet(x) = "M#{x}"
end
class K
  include M
  def hi = 1
  def add(a, b) = a + b
  def greet(x) = "K#{x}" + super
  def only_k = :k
  def self.make = :kmake
end
class L < K
  def hi = 2
  def add(a, b) = a * b
  def greet(x) = "L#{x}"
  def self.make = :lmake
end
o = L.new
[:hi, :add, :greet, :only_k].each do |s|
  m = o.method(s)
  sm = m.super_method
  p [s, sm&.owner, sm&.name]
end
s = :add
p o.method(s).super_method.call(3, 4)
s = :greet
p o.method(s).super_method.call("!")
p o.method(s).super_method.super_method.call("?")
p o.method(s).super_method.super_method.super_method
t = :make
p L.method(t).super_method.call
s = :only_k
p o.method(s).super_method
class K
  def to_s = "K!"
end
s = :hi
p L.new.method(s).super_method.call
