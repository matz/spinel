# A catch block whose throw and last value are objects of two subclasses of
# one class that another value joins: the catch's value holds each.
class Fruit
  def initialize(n) = @n = n
  def name = "fruit#{@n}"
end
class Apple < Fruit
  def name = "apple#{@n}"
end
class Pear < Fruit
  def name = "pear#{@n}"
end
def pick(i) = i.odd? ? Apple.new(i) : Pear.new(i)
[1, 2].each do |i|
  v = catch(:t) do
    throw :t, Apple.new(i) if i.odd?
    Pear.new(i)
  end
  puts v.name
end
