# instance_variable_defined? with a computed name on an object the program
# holds by value answers by the name, also on self in its methods.
class C
  def initialize
    @x = 1
  end
end
o = C.new
p o.instance_variable_defined?(:@x)
n = :@x
p o.instance_variable_defined?(n)
p o.instance_variable_defined?((nil; :@x))
p o.instance_variable_defined?("@y")
m = "@x"
p o.instance_variable_defined?(m)
begin
  o.instance_variable_defined?((nil; :bad))
rescue NameError => e
  p e.message
end
class D
  def initialize(c) = (@a = 1 if c)
end
k = :@a
p D.new(true).instance_variable_defined?(k)
p D.new(false).instance_variable_defined?(k)
class E
  def initialize(n)
    @x = 1
    p self.instance_variable_defined?(n)
  end
  def q(n) = self.instance_variable_defined?(n)
  def r(n) = instance_variable_defined?(n)
end
e = E.new(:@x)
p e.q(:@x), e.r(:@y)
