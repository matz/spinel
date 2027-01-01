# A block that yields in a method and goes on by its super to one that keeps it
# reads and writes the variables around it.
class Base
  def walk(*a, &b)
    @b = b
    [a, b.call(1)]
  end

  def again = @b.call(7)
end

class Sub < Base
  def walk(*a)
    yield 0
    super
  end
end

class Named < Base
  def walk(a, &b)
    yield 0
    super(a + 1, &b)
  end
end

class Deep < Sub
  def walk(*a)
    yield 5
    super
  end
end

2.times { |i| p Sub.new.walk(i) { |x| x + i } }
%w[a b].each { |s| p Named.new.walk(1) { |x| s + x.to_s } }

n = 0
s = Sub.new
s.walk(1) { |x| n += x }
p n
s.again
p n
Deep.new.walk(2) { |x| n += x }
p n

def find(i)
  z = i * 2
  Sub.new.walk(i) { |x| return [x, z] if x == 1 }
  :none
end
p find(4)

# an initialize, and a module's method
class Holder
  def initialize(&b) = @b = b
  def run = @b.call(2)
end
class Loud < Holder
  def initialize
    yield 0
    super
  end
end
seen = []
h = Loud.new { |x| seen << x }
h.run
p seen

module Twice
  def go(&b) = b.call(2)
end
class User
  include Twice
  def go
    yield 0
    super
  end
end
t = 0
User.new.go { |x| t += x + 1 }
p t

# a break leaves the call, from the yield or from the kept block
p Sub.new.walk(1) { |x| break x + 9 if x == 1 }
p Deep.new.walk(1) { |x| break :first if x == 5 }
p Sub.new.walk(1) { |x| break :never if x == 5; x }
s.walk(1) { |x| break x if x == 7 }
begin
  s.again
rescue LocalJumpError => e
  puts e.message
end
