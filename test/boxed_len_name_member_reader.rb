# size, length and count on a boxed receiver that may be an object whose
# member or attr_reader of the name holds a value of another kind: that value.
def id(v) = v
Size = Data.define(:w, :h)
Other = Data.define(:w)
Box = Data.define(:size) do
  def self.a = new(size: id(Size).new(w: 3, h: 4))
  def self.b = self.new(size: Size.new(w: 5, h: 6))
end
[Other.new(w: 2), Box.b.size].each { |o| p o.w }

Bag = Data.define(:size)
b = id(Bag.new(size: id(:x)))
Bag.new(size: 4)
x = [b, "s"][0]
p x.size
p [Bag.new(size: 7), "abc", [1, 2]].map(&:size)

St = Struct.new(:length)
s = St.new(id("long"))
St.new(3)
y = [s, [1]][0]
p y.length

class Holder
  attr_reader :count
  def initialize(v) = @count = v
end
h = [Holder.new(id("many")), "zz"][0]
Holder.new(1)
p h.count
p [Holder.new(2), "abc"].map(&:size) rescue p $!.class
