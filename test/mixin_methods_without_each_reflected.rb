# A class that includes Enumerable or Comparable has the module's methods,
# for respond_to? and method_defined?, whether or not it defines each or <=>.
class Bag
  include Enumerable
end
p Bag.new.respond_to?(:map)
p Bag.method_defined?(:map)
p Bag.public_method_defined?(:select)
p Bag.private_method_defined?(:map)
p Bag.method_defined?(:map, false)
class Ver
  include Comparable
end
p Ver.new.respond_to?(:clamp)
p Ver.method_defined?(:between?)
class Plain
end
p Plain.new.respond_to?(:map)
