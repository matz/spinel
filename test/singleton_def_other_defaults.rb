# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def min(a, b = 2) = [a, b]
end
o = Bag.new
p o.min(1)
def o.min(a, b = 7) = [b, a]
p o.min(1)
p o.dup.min(1)
