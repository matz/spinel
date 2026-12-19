# A reader's ivar a helper pushes an Integer into, where the reader's
# name is one Ruby calls by itself (Array() calls to_a): a String pushed
# through what Array() answers reaches the ivar.
class Bag
  attr_reader :to_a

  def initialize
    @to_a = []
  end
end

def add(x) = x << 1

b = Bag.new
add(b.to_a)
Array(b) << "s"
p b.to_a
