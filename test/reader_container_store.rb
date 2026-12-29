# An Array stored in the Hash or Array an object holds, through a reader or in the
# class, takes another kind of element when it is read the other way.

class Box
  attr_reader :rows
  def initialize = @rows = {}
  def push(k, v) = @rows[k] << v
end
a = [1]
r = Box.new
r.rows[:x] = a
r.push(:x, "s")
p a
b = [2]
t = r.rows
t[:y] = b
r.push(:y, "s")
r.rows[:y] << :z
p b

class Kept
  attr_reader :rows
  def initialize = @rows = {}
  def add(k, a) = @rows[k] = a
end
class KeptSub < Kept
end
b = [2]
s = KeptSub.new
s.add(:y, b)
s.rows[:y] << "s"
p b

class Tray
  attr_reader :rows
  def initialize = @rows = {}
end
class TraySub < Tray
  def push(k, v) = @rows[k] << v
end
b = [2]
s = TraySub.new
s.rows[:y] = b
s.push(:y, "s")
p b

class Shelf
  attr_accessor :rows
  def initialize = self.rows = {}
  def add(k, a)
    rows[k] = a
  end
  def list = (@list ||= [])
  def push(k, v)
    rows[k] << v
    list[0] << v
  end
end
a = [1]
r = Shelf.new
r.add(:x, a)
r.list << a
r.push(:x, "s")
p a
h = {}
r.rows = h
c = [3]
h[:z] = c
r.list[0] = c
r.push(:z, :q)
p c, h

Row = Struct.new(:rows)
s = Row.new({})
a = [1]
s.rows[:x] = a
s.rows[:x] << "s"
p a, s
def add(s, a) = s.rows[:y] = a
b = [2]
add(s, b)
s.rows[:y] << nil
p b

class Memo
  def rows = @rows ||= {}
  def items
    @items = [] unless @items
    @items
  end
end
r = Memo.new
a = [1]
r.rows[:x] = a
r.rows[:x] << "s"
p a
b = [2]
r.items << b
r.items.first << "t"
r.items.last << :u
p b
