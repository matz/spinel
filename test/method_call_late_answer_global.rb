# A Method's call answers what the method answers, also where that settles
# only late: here an Array a helper fills through its parameter. Stored in
# a global, the answer is that Array, not an Integer.
def fill_one(list, v) = list.fill(v, 0, 1)

class Box
  def initialize
    @items = []
  end

  def add(v) = fill_one(@items, v)
end

m = Box.new.method(:add)
$got = m.call(7)
p $got
p $got.size
