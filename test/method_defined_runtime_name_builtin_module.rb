# method_defined? with a name the run time gives, on a class that includes
# Comparable or Enumerable (itself or through its superclass): the
# module's methods are defined there, inherited, not own.
class Ver
  include Comparable
end
class SubVer < Ver; end
class Bag
  include Enumerable
  def each = yield(1)
end
h = { k: :between?, j: nil, e: :each_slice, m: :map, x: :nothing_here }
p Ver.method_defined?(h[:k])
p SubVer.method_defined?(h[:k])
p Ver.method_defined?(h[:k], false)
p Bag.method_defined?(h[:e])
p Bag.method_defined?(h[:m])
p Bag.method_defined?(h[:x])
p Ver.method_defined?(h[:e])
p Bag.public_method_defined?(h[:m])
p Bag.private_method_defined?(h[:m])
