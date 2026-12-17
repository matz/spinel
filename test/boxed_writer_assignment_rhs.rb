# Assignment has to return the same RHS on both sides of Class dispatch.
class Item
  attr_accessor :count
end
class Counter
  def self.count=(n)
    @seen = n
    :ignored
  end
  def self.seen = @seen
end

def assign(obj, value) = (obj.count = value)
item = Item.new
p assign(item, 3), item.count
p assign(Counter, "four"), Counter.seen
p assign(item, nil), item.count

# An explicit call still returns the class method's own answer.
def invoke(obj, value) = obj.public_send(:count=, value)
p invoke(Counter, 5), Counter.seen
p invoke(item, 7), item.count
