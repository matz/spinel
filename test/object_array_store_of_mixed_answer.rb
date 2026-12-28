# An Array of one class's objects that also takes the answer of a method that
# is the object on one path and a number, a Symbol or an Array on another: the
# element is that value, not nil.
class Item
  def pick(n)
    case n
    when 1 then 9
    when 2 then :sym
    when 3 then [1, 2]
    when 4 then nil
    else self
    end
  end

  def one(n) = n == 1 ? 9 : self
  def float(n) = n == 1 ? 1.5 : self
  def maybe(n) = n == 1 ? nil : self
end

a = [Item.new]
a[0] = a[0].one(1)
p a[0]
a = [Item.new]
a << a[0].one(1) << a[0].one(2)
a.each { |x| p x.class }
a = [Item.new]
a.unshift(a[0].float(1))
p a[0]
a = [Item.new]
a.insert(1, a[0].pick(2), a[0].pick(3), a[0].pick(4))
p a[1], a[2], a[3], a[0].class

b = []
b << Item.new.maybe(2) << Item.new.maybe(1)
p b[0].class, b[1]

class Holder
  def initialize = @list = [Item.new]

  def swap
    @list[0] = @list[0].one(1)
    @list[0]
  end
end
p Holder.new.swap

class Ghost
  def method_missing(name, *args) = name == :foo ? 9 : super
  def respond_to_missing?(name, priv = false) = name == :foo
end

g = [Ghost.new]
g[0] = g[0].foo
p g[0]
g = [Ghost.new]
v = g[0].foo
g << v
p g[1], g[0].class
begin
  g[0].bar
rescue NoMethodError => e
  puts e.message
end

# a conditional's value, and an attribute written with both
def flag(n) = n == 1
a = [Item.new]
a << (flag(1) ? 9 : Item.new) << (flag(2) ? 9 : Item.new)
p a[1], a[2].class

class Box
  attr_accessor :held
end
box = Box.new
box.held = 9
other = Box.new
other.held = Item.new
a = [Item.new]
a << box.held << other.held
p a[1], a[2].class
