# A prepended module's attr_reader, attr_writer and attr_accessor answer in front of the class's own methods.
module M0
  attr_writer :v
end
class C0
  prepend M0
  def get = @v
end
c = C0.new
c.v = 3
p c.get
module M1
  attr_accessor :v
end
class C1
  prepend M1
end
c = C1.new
c.v = 3
p c.v
module M2
  attr_writer :v
end
class C2
  prepend M2
  attr_accessor :v
end
c = C2.new
c.v = 3
p c.v
module M3
  attr_writer :v
end
class C3
  prepend M3
  attr_reader :v
  def v=(x)
    @v = x * 2
  end
end
c = C3.new
c.v = 3
p c.v
module M4
  attr_reader :v
end
class C4
  prepend M4
  def initialize = @v = 5
  def v = 6
end
p C4.new.v
module M5
  attr_writer :v
end
class C5
  prepend M5
  attr_reader :v
  def set(x) = self.v = x
end
c = C5.new
c.set(4)
p c.v
c.send(:v=, 5)
p c.v
x = [c, 1].first
x.v = 6
p x.v
p c.respond_to?(:v=)
class D5 < C5
end
d = D5.new
d.v = 8
p d.v
d.v += 1
p d.v
module N6
  attr_accessor :v
end
module M6
  include N6
end
class C6
  prepend M6
  def v = 1
end
c = C6.new
c.v = 3
p c.v
class E6
  include N6
end
e = E6.new
e.v = 5
p e.v
module M7
  attr_accessor :v
  private :v=
  def set(x) = self.v = x
end
class C7
  prepend M7
end
c = C7.new
c.set(3)
p c.v
begin
  c.v = 4
rescue NoMethodError => e
  puts e.message
end
module P7
  attr_reader :w
end
class C7
  class << self
    prepend P7
    def w = 9
  end
end
p C7.w
module M8
  attr_accessor :foo
  attr_writer :to_ary
end
class Pp8
  prepend M8
end
o = Pp8.new
o.to_ary = [1, 2]
o.foo = 3
p o.foo
module Loud
  attr_accessor :name
  def hello = "#{name}!"
end
class Dog
  prepend Loud
  def name = "dog"
  def name=(n)
    @name = "own #{n}"
  end
  def both = [name, self.name, @name]
end
d = Dog.new
p d.name, d.hello
d.name = "rex"
p d.name, d.hello, d.both
d.name += "y"
d.name ||= "none"
p d.name
[d, Dog.new].each { |x| p x.name }
p [d].map(&:name), d.public_send(:name)
class Cat
  prepend Loud
end
class Kitten < Cat
  def name = "kit #{super}"
end
k = Kitten.new
k.name = "tom"
p k.name, k.hello
