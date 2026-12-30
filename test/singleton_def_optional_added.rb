# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def one(a) = [:c, a]
end
o = Bag.new
p o.one(1)
def o.one(a, b = 7) = [:s, a, b]
p o.one(1), o.one(1, 2), o.dup.one(4)
