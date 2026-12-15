# spinel: gc-stress
# The proc form must keep the fresh receiver alive while the rest array
# is allocated, with or without a block. Check the receiver after a GC.
class Object
  def probe(*args)
    GC.start
    block_given? ? yield(self, args) : [self.class, args]
  end
end

class Item
end

p Item.new.probe(1)
p Item.new.probe(2) { |obj, args| [obj.class, args] }
