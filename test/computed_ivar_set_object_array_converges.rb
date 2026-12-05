# An ivar built as an Array of objects in a class a computed-name
# instance_variable_set can reach: the computed write boxes the slot, and
# the object-array narrowing pinned it back each round, so the analysis
# never settled. A subclass's computed write counts too: the decision on
# the parent's slot is copied into the subclass's.
class Entry
  def initialize(n) = @n = n
  def n = @n
end
class Conn
  def initialize
    @open = []
  end
  def add(n) = @open.push(Entry.new(n))
  def size = @open.length
  def first_n = @open[0].n
end
c = Conn.new
c.add(1)
c.add(2)
p c.size
p c.first_n
name = "@" + "open"
c.instance_variable_set(name, [Entry.new(5)]) if ARGV.size > 5
p c.first_n
class Pool
  def initialize
    @items = []
  end
  def add(n) = @items.push(Entry.new(n))
  def first_n = @items[0].n
end
class SubPool < Pool
end
s = SubPool.new
s.add(3)
p s.first_n
s.instance_variable_set("@" + "items", [Entry.new(6)]) if ARGV.size > 5
q = Pool.new
q.add(4)
p q.first_n
