# a call of an attr_reader at one node, whose receiver and method change
class A
  attr_reader :x
  def initialize(x) = @x = x
  def eq?(o) = o.secret == @x
  protected
  attr_reader :secret
end
class B
  def x = "method"
end
class C < A
  private :x
end
class L < Array
  attr_reader :x
  def initialize(x) = (super(); @x = x)
end

def read(o)
  o.x
rescue NoMethodError => e
  e.message[/private method 'x'|undefined method 'x'/]
end

a = A.new(1)
3.times { p read(a) }
p read(B.new), read(a), read(C.new(2)), read(a), read(L.new(3)), read(L.new(4)), read(nil), read(5), read(a)

def a.x = "singleton"
p read(a), read(A.new(6))

class A
  def x = "again #{@x}"
end
p read(A.new(7))
class A
  attr_reader :x
end
p read(A.new(8)), read(A.new(9))
A.undef_method(:x)
p read(A.new(10)), read(B.new)

begin
  A.new(1).secret
rescue NoMethodError => e
  puts e.message[/protected method 'secret'/]
end
p A.new(nil).eq?(A.new(1))

class Field
  attr_reader :value
  def initialize(value) = @value = value
end

module Override
  refine Field do
    def value = :refined
  end
end

using Override
3.times { p Field.new(42).value }
