# Object's own undef_method and class method answer in the body of a class, a builtin one too.
class Object
  def self.undef_method(*a) = p([self, a])
end
class Integer; undef_method :to_s; end
p 3.to_s
class Integer; undef_method :to_i, :to_f; end
p 3.to_f
class Foo
  def a = 1
  undef_method :a
end
Foo.undef_method :a
p Foo.new.a
class Object
  def self.hi(*a) = p([self, a])
end
class Integer
  hi :x
  @y = hi 1, 2
end
class Foo; hi :y; end
