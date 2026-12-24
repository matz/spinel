module Pretty; def to_s = "pretty"; end
class Animal; def to_s = "animal"; end
class Dog < Animal; end
d = Dog.new
puts d
class Dog; include Pretty; end
puts d
