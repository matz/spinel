# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def two(a, b) = [:c, a, b]
end
o = Bag.new
p o.two(1, 2)
def o.two(*a) = [:s, a]
p o.two(1, 2), o.two(1), o.dup.two(4, 5)
