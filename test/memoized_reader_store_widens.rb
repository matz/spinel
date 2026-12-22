# a store through a reader that memoizes its Array with `||=` widens the
# Array, as a store through a plain reader does
class Items
  def list = (@list ||= [1])
  def add(x) = (list << x)
end
i = Items.new
i.add("x")
p i.list

class Ends
  def list
    @list ||= [1.5]
  end
end
e = Ends.new
e.list << :y
p e.list

class Tailed
  def initialize = (@list = nil)
  def list
    @list ||= ["a"]
    @list
  end
end
t = Tailed.new
t.list << 2
t.list[0] = :z
p t.list

class Bare
  def list = @list ||= [1]
  def add = (list << "x")
end
b = Bare.new
b.add
p b.list, b.list.size
