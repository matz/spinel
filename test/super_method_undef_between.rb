# super_method of a Method taken before an undef: an undef_method that has run
# in a class between the Method's class and the next method up answers nil,
# also where that next method has a def that never ran.
class Root
  def read = 7 if ARGV.size > 99
  def read = 10
  def self.make = 8 if ARGV.size > 99
  def self.make = 20
end
class Base < Root
end
class Parent < Base
  def self.make = 21
end
class Child < Parent
  def read = 0
end
top = Child.new.method(:read)
un = Child.instance_method(:read)
class Parent
  def read = 3
end
saved = top.super_method
made = Parent.method(:make)
p saved.call, saved.super_method.call, made.super_method.call
class Base
  undef_method :read
  class << self
    undef_method :make
  end
end
p saved.super_method
p top.super_method.super_method
p un.super_method.super_method
p Child.new.method(:read).super_method.super_method
p made.super_method

# a Method another method answered, past an undef under a condition
class Top
  def item = 11
end
class Mid < Top
end
class Leaf < Mid
  def item = 0
end
def take(o) = o.method(:item)
leaf = take(Leaf.new)
p leaf.super_method.call
if ARGV.empty?
  class Mid
    undef_method :item
  end
end
p leaf.super_method
class Mid
  def item = 5
end
p leaf.super_method.call
p leaf.super_method.super_method.call
