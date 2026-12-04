# instance_variable_defined? with a literal name on a class value, with no
# reflective set in the program: an ivar that holds nil is defined once
# assigned, and one a class method assigns later is undefined before it
class A
  @x = nil
  @y = 5
  def self.x = @x
end

class B
  @x = 1
  def self.clear = @x = nil
end

class C
  def self.late! = @x = nil
end

class D
end

def hx(k) = k.instance_variable_defined?(:@x)

p hx(A), hx(B), hx(C), hx(D)
B.clear
p hx(B), B.instance_variable_get(:@x)
p hx(C)
C.late!
p hx(C)
k = [A, Object][ARGV.size]
p k.instance_variable_defined?(:@x), k.instance_variable_defined?(:@y)
