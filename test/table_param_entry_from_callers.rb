# `@t[i][j]` over a table whose rows a method's parameter stores
# (`def map(a, peek) = @fetch[a] = peek`) read each element as an Integer,
# whatever the callers handed the parameter: a Hash's String value, a
# String's character or a Method that answers a String came back as 0 or
# as a pointer. The rows now count as entries only when every caller hands
# one.

class Rows
  def initialize = @fetch = [nil] * 4
  def map(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
r = Rows.new
r.map(0, [1, 2, 3, 4])
r.map(1, {1 => "x"})
r.map(2, "str")
p r.fetch(0), r.fetch(1), r.fetch(2)

class Bound
  def initialize = @fetch = [nil] * 4
  def peek_io(a) = a * 100
  def peek_s(a) = "v#{a}"
  def map(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
b = Bound.new
b.map(0, b.method(:peek_io))
b.map(1, b.method(:peek_s))
p b.fetch(0), b.fetch(1)

# a caller that hands the parameter on from its own parameter
class Relay
  def initialize = @fetch = [nil] * 4
  def peek_s(a) = "w#{a}"
  def map(a, peek) = @fetch[a] = peek
  def setup(a, entry) = map(a, entry)
  def fetch(a) = @fetch[a][a]
end
y = Relay.new
y.setup(2, y.method(:peek_s))
y.map(3, [0, 0, 0, 9])
p y.fetch(2), y.fetch(3)

# a call by send hands a String row too
class Sent
  def initialize = @fetch = [nil] * 4
  def put(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
z = Sent.new
z.put(0, [5, 6])
z.send(:put, 1, ["a", "b"])
p z.fetch(0), z.fetch(1)

# a table of bound methods and Integer Arrays from every caller still
# reads an Integer
class Mem
  def initialize = @fetch = [nil] * 4
  def peek_io(a) = a * 100
  def map(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
m = Mem.new
m.map(0, m.method(:peek_io))
m.map(1, [5, 6, 7, 8])
p m.fetch(0) + m.fetch(1)

# a caller whose receiver is a read of the same table: the check does not
# start itself again
class Integer
  def put(a, row) = nil
end
class Rows
  def initialize = @fetch = [nil] * 2
  def put(a, row) = @fetch[a] = row
  def peek(a) = a + 1
  def read(a) = @fetch[a][a]
  def run = @fetch[0][0].put(0, [3, 4])
end
w = Rows.new
w.put(0, [1, 2])
w.put(1, w.method(:peek))
w.run
p w.read(0), w.read(1)

class Absed
  def initialize = @t = [nil] * 2
  def abs(i, row) = @t[i] = row
  def pk(a) = a - 5
  def value(i) = @t[i][i].abs
end
q = Absed.new
q.abs(0, [-3, 4])
q.abs(1, q.method(:pk))
p q.value(0), q.value(1)

# a write to the parameter in a block of its method
class InBlock
  def initialize = @fetch = [nil] * 4
  def peek_s(a) = "s#{a}"
  def peek_i(a) = a * 7
  def map(a, peek)
    [1].each { peek = method(:peek_s) if a == 1 }
    @fetch[a] = peek
  end
  def fetch(a) = @fetch[a][a]
end
v = InBlock.new
v.map(0, v.method(:peek_i))
v.map(1, v.method(:peek_i))
p v.fetch(0), v.fetch(1)

# a caller's argument that reads the same table
class ArgRead
  def initialize = @t = [[1, 2], nil]
  def put(a, row) = @t[a] = row
  def run = put(1, @t[0][0].method(:+))
  def read(a) = @t[a][a]
end
x = ArgRead.new
x.run
p x.read(1)

# a respond_to? of the setter's name only asks of it
class Asked
  def initialize = @fetch = [nil] * 2
  def peek(a) = a + 2
  def map(a, peek) = @fetch[a] = peek
  def fetch(a) = @fetch[a][a]
end
k = Asked.new
k.map(0, [5])
k.map(1, k.method(:peek))
p k.respond_to?(:map), k.fetch(0) + k.fetch(1)
