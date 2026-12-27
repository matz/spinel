# a push into a boxed receiver holding an Array subclass instance widens
# the subclass's Array as a push into a typed instance does
class Names < Array
  def initialize(*names)
  end
end
class Bag < Array; end
b = Bag.new
b.push("y")
b = (ARGV.empty? ? b : [])
p b
p Bag.new([1, 2]), Bag.new(3) { |i| i * i }, Bag.new(2, 0), Bag.new

class Box < Array
  def push(v) = super(v.to_s)
end
x = Box.new
x.push(5)
x = (ARGV.empty? ? x : [])
x.push(6)
p x, Box.new([7])

class Sack < Array; end
c = ARGV.empty? ? Sack.new([1]) : nil
c.push("s")
p c, Sack.new([2, 3])
