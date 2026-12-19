# A reader's empty ivar a helper pushes an Integer into, also handed alone
# to a method whose optional parameter comes before a required one: the
# argument binds the required parameter, which keeps it in a global, so a
# String pushed through the global reaches the ivar. The check has to read
# the parameter the call binds, not the one at the argument's position.

class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

def add(a = 3, xs)
  $g = xs
  a
end

o = C.new
fill(o.items)
add(o.items)
$g << "s"
p o.items

class D
  attr_reader :items

  def initialize
    @items = []
  end
end

def put(a = 3, xs)
  xs << 2
  a
end

d = D.new
fill(d.items)
put(d.items)
put(4, d.items)
p d.items.sum
