# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def kw(a, k: 1) = [:c, a, k]
end
o = Bag.new
p o.kw(1)
def o.kw(a, k: 9) = [:s, a, k]
p o.kw(1), o.kw(1, k: 3), o.dup.kw(3)
