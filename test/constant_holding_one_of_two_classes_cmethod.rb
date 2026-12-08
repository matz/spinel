# A constant written one of two classes in a branch, called a class method
# of: each class's method is emitted, and the call runs the one the branch
# picked.
class A
  def self.n = :a
end
class B
  def self.n = :b
end
if ARGV.empty?
  Pick = A
else
  Pick = B
end
p Pick.n

class C
  def self.m(x) = x + 1
end
class D
  def self.m(x) = x * 10
end
Two = ARGV.empty? ? D : C
p Two.m(4)
