# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def go(a) = [:c, a]
end
module M
  def go(a, b = 7) = [:m, a, b]
end
o = Bag.new
p o.go(1)
o.extend(M)
p o.go(1), o.go(1, 2), o.dup.go(3)
