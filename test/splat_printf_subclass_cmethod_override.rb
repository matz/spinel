# A bare printf with a splat in a class method, where the one printf the program defines is a subclass's class method.
class A
  def self.go(*a) = printf("%d-%d\n", *a)
  def self.fmt(f, *a) = printf(f, *a)
end
class B < A
  def self.printf(*a) = p([:b, a])
end
class C < A
  class << self
    def printf(*a) = p([:c, a])
  end
end
class D < B
end
[A, B, C, D].each do |k|
  k.go(1, 2)
  k.fmt("%s|%s\n", :x, "y")
end
A.go(3, 4)
B.go(3, 4)
D.fmt("%s\n", 5)
