# An override which hands an optional parameter on by `super` to a module's
# method with an Array default.
class Dog; def say = "dog"; end
class Cat; def say = "cat"; end

module M; def two(a, b = [Dog.new]) = b.map(&:say); end

class A
  include M
  def two(a, b = nil) = b ? super(a, b) : super(a)
end

module N; def two(a, b = nil) = b ? super(a, b) : super(a); end
class B; extend M; extend N; end

p A.new.two(1), A.new.two(1, [Cat.new]), A.new.two(1, [Dog.new])
x = B
p x.two(1), x.two(1, [Cat.new])
