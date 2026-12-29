# `for x in o` calls o.each, so it runs the each in force where the loop
# runs, as `o.each { }` there does.
class Bag
  def each
    yield 1
    yield 2
  end
end
b = Bag.new
n = 0
for x in b
  n += x
end
p n
class Bag
  def each
    yield 9
  end
end
n = 0
for x in b
  n += x
end
p n
class Bag2
  def each
    yield 1
    yield 2
  end
end
def walk2(b)
  r = []
  for x in b
    r << x
  end
  r
end
b = Bag2.new
p walk2(b)
class Bag2
  def each
    yield 9
  end
end
p walk2(b)
class Bag3
  def each
    yield 1, 2
    yield [3, 4]
  end
end
def walk3(o)
  r = []
  for a, b in o
    r << [a, b]
  end
  r
end
o = Bag3.new
for a, b in o
  p [a, b]
end
p walk3(o)
class Bag3
  def each
    yield 9, 8, 7
    yield 6
  end
end
for a, b in o
  p [a, b]
end
p walk3(o)
for a, *b in o
  p [a, b]
end
class Bag4
  def each = yield(1)
  def other = yield(2)
end
def walk4(b)
  r = []
  for x in b
    r << x
  end
  r
end
b = Bag4.new
for x in b
  p x
end
p walk4(b)
class Bag4
  alias each other
end
for x in b
  p x
end
p walk4(b)
class Bag5; end
def walk5(b)
  r = []
  for x in b
    r << x
  end
  r
rescue NoMethodError => e
  e.message
end
b = Bag5.new
p walk5(b)
class Bag5
  def each = yield(7)
end
p walk5(b)
module W6
  def each
    yield 7
    super
  end
end
class Base6
  def each = yield(1)
end
class Bag6 < Base6; end
def walk6(b)
  r = []
  for x in b
    r << x
  end
  r
end
b = Bag6.new
for x in b
  p x
end
p walk6(b)
class Bag6
  include W6
end
for x in b
  p x
end
p walk6(b)
class Base7
  def each = yield(:base)
end
class Bag7 < Base7
  def each
    yield 1
    yield 2
  end
end
def walk7(b)
  r = []
  for x in b
    r << x
  end
  r
rescue NoMethodError => e
  e.message
end
b = Bag7.new
r = []
for x in b
  r << x
end
p r
p walk7(b)
class Bag7
  undef_method :each
end
p walk7(b)
begin
  r = []
  for x in b
    r << x
  end
  p r
rescue NoMethodError => e
  p e.message
end
class Bag8
  def each = yield(1)
  def nx
    v = for x in self
      next if x == 1
      break x
    end
    v
  end
end
p Bag8.new.nx
class Bag8
  def each = yield(8)
end
p Bag8.new.nx
