# An ivar built as an Array of objects in a class a computed-name
# instance_variable_set can reach: the computed write boxes the slot, and
# the object-array narrowing pinned it back each round, so the analysis
# never settled.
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
