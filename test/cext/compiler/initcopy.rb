require_relative "initcopy"

class Item
end
class Child < Item
end
a = Item.new
b = Item.new
p InitCopy.check(a, b).equal?(a)
p InitCopy.needed?(a, b)
p InitCopy.check([1], [2])
begin
  InitCopy.check(a, Child.new)
rescue TypeError => e
  p e.message
end
a.freeze
p InitCopy.check(a, a).equal?(a)
p InitCopy.needed?(a, a)
begin
  InitCopy.check(a, b)
rescue FrozenError => e
  p e.receiver.equal?(a)
end
