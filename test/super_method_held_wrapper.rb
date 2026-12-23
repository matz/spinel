class Base
  def read = :base
end
class Parent < Base
  def read = :old
end
class Child < Parent
  def read = :child
end
class Other < Base
  def read = :other
end

o = Child.new
o = 1 unless ARGV.empty?
m = o.method(:read)
saved = m.super_method
p saved.call
p m.super_method.super_method.call
p [m].first.super_method.call

class Parent
  def read = :new
end
p m.super_method.call
m = o.method(:read)
p m.super_method.call
p m.super_method.super_method.call
p saved.call
p [m].first.super_method.call

other = Other.new
other = 1 unless ARGV.empty?
m = other.method(:read)
p m.super_method.call
p m.super_method.super_method

module Only
  def sole = :only
end
class Included
  include Only
end
obj = [Included.new].first
single = obj.method(:sole)
single = obj.method(:sole)
p single.super_method.nil?

mixed = [Other.new].first.method(:read)
mixed = Child.new.method(:read) unless ARGV.empty?
p mixed.super_method&.super_method

base = Base.new
boxed = [base].first
before = boxed.method(:read)
before = Other.new.method(:read) unless ARGV.empty?
def base.read = :singleton
p before.super_method

held = Child.instance_method(:read)
held = (ARGV.empty? ? mixed : mixed.dup).super_method.unbind unless ARGV.empty?
p held.super_method.nil?

class Empty
end
class Leaf < Empty
  def late = :leaf
end
leaf = [Leaf.new].first
item = leaf.method(:late)
item = leaf.method(:late)
p item.super_method.nil?
class Empty
  def late = :late
end
