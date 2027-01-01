# A class method that defines, under a name it builds, a method of a class or module it names.
class K
  module Gen
  end
  include Gen
  def self.opt(n, v)
    Gen.define_method(n) { v }
    Gen.define_method("#{n}?") { [1, 2].map { |x| [x, v] } }
    Gen.send(:define_method, "#{n}=") { |q| @q = [q, v] }
  end
  opt :a, 5
  opt :b, String
  def a = [super, :over]
end
k = K.new
k.a = 3
p k.a, k.a?, k.b, k.b?, K.instance_methods(false), K::Gen.instance_methods(false).sort

# a module the program makes, and one with a body
class Made
  Gen = Module.new do
    def base = :base
  end
  include Gen
  def self.m(n)
    Gen.define_method(n) { [n, base] }
  end
  m :a
  m :b
  def a = [super, 1]
end
p Made.new.a, Made.new.b, Made::Gen.instance_methods(false).sort

# for each name, on a class that has the method already
class Store
  def x = :old
end
class User
  def self.reg(*names)
    names.each { |n| Store.define_method(n) { [n, self.class] } }
  end
  p Store.new.x
  reg :x, :y
  p Store.new.x
end
p Store.new.y, User.new.respond_to?(:y)

# a class made by Class.new decides as a class with a body does
class Animal; end
Cat = Class.new(Animal)
Odd = Class.new
class Base
  def self.field(n, type)
    if type < Animal
      define_method(n) { "animal #{type.name}" }
    elsif type == Odd
      define_method(n) { "odd" }
    end
  end
  field :a, Cat
  field :b, Odd
end
p Base.new.a, Base.new.b
