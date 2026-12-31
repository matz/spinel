# A row that a class's own reader hands out is the Array it was built as, whatever builtin's name the reader has:
# a push of another kind through `list.last` or `list[0]` reaches it.
class Rows
  def initialize(rows) = @rows = rows
  def first = @rows.first
  def last = @rows.last
  def [](i) = @rows[i]
  def fetch(i) = @rows.fetch(i)
end
a = [1]
b = [2]
c = [3]
d = [4]
list = Rows.new([a, b, c, d])
list.first << "s"
list[1] << :x
list.fetch(2) << nil
list.last << 1.5
p a, b, c, d

# a reader whose body reads something else than its name says
class Swapped
  def initialize(rows) = @rows = rows
  def last = @rows.first
  def first
    @rows[-1]
  end
end
e = [1]
f = [2]
sw = Swapped.new([e, f])
sw.last << "e"
r = sw.first
r << "f"
p e, f

# two containers down
g = [1]
nest = Rows.new([[g]])
nest.last[0] << "s"
nest[0].first << nil
p g

# a receiver that is an Array or the program's object, and a subclass with a reader of its own
class Backward < Rows
  def last = @rows.first
end
h = [1]
i = [2]
[[h], Rows.new([i])].each { |x| x.last << "s" }
j = [3]
k = [4]
[Rows.new([j, k]), Backward.new([j, k])].each { |x| x.last << :z }
p h, i, j, k

# a method of its own with arguments, answering no row
class Other
  def first(n) = [n]
  def last = "last"
  def fetch(key, d = nil) = d
end
o = Other.new
m = o.first(1)
m << "s"
p m, o.last, o.fetch(:a, [1]) << :q

# rows that stay of one kind
n = Rows.new([[1, 2], [3]])
n.last << 4
p n[0].sum, n.last.max
