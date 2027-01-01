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
# start itself again (a setter name no Symbol names, so the walk runs)
class Integer
  def place_row(a, row) = nil
end
class Placed
  def initialize = @fetch = [nil] * 2
  def place_row(a, row) = @fetch[a] = row
  def peek(a) = a + 1
  def read(a) = @fetch[a][a]
  def run = @fetch[0][0].place_row(0, [3, 4])
end
w = Placed.new
w.place_row(0, [1, 2])
w.place_row(1, w.method(:peek))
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
  def stash_row(a, row) = @t[a] = row
  def run = stash_row(1, @t[0][0].method(:+))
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

# a class method's callers on a constant receiver count too
class ClassRows
  def self.reset = @t = [[1, 2], nil]
  def self.store_row(a, row) = @t[a] = row
  def self.read(a) = @t[a][a]
end
ClassRows.reset
ClassRows.store_row(0, [3, 4])
ClassRows.store_row(1, {1 => "x"})
p ClassRows.read(0), ClassRows.read(1)

# relays that hand the row on, two calls each, and a call back into them
# from the setter: a String row two relays deep is seen (and the walk
# reaches each relay once)
class Relays
  def initialize = @t = [nil] * 4
  def pk(a) = a + 1
  def keep(a, row)
    e = row
    @t[a] = e
    hop3(a + 1, e) if a > 100
  end
  def hop0(a, row) = keep(a, row)
  def hop0b(a, row) = keep(a, row)
  def hop1(a, row) = (hop0(a, row); hop0b(a, row))
  def hop1b(a, row) = (hop0(a, row); hop0b(a, row))
  def hop2(a, row) = (hop1(a, row); hop1b(a, row))
  def hop2b(a, row) = (hop1(a, row); hop1b(a, row))
  def hop3(a, row) = (hop2(a, row); hop2b(a, row))
  def read(a) = @t[a][a]
end
rl = Relays.new
rl.keep(0, [1, 2])
rl.keep(1, rl.method(:pk))
rl.hop2(2, "xyz")
p rl.read(0) + rl.read(1), rl.read(2)

# a block's boxed parameter handed on through relays: what the block is
# given is not proven, so the String row stays a String (each shape in its
# own class, with a setter name used nowhere else)
class BlockDirect
  def initialize = @t = [nil] * 2
  def keep_blockdirect(i, row) = @t[i] = row
  def hop(i, row) = keep_blockdirect(i, row)
  def relay(i, row) = hop(i, row)
  def pk(i) = i + 1
  def read(i) = @t[i][i]
end
br = BlockDirect.new
[[0, br.method(:pk)], [1, "xyz"]].each { |i, row| br.relay(i, row) }
p br.read(0), br.read(1)
class BlockLambda
  def initialize = @t = [nil] * 2
  def keep_blocklambda(i, row) = @t[i] = row
  def hop(i, row) = keep_blocklambda(i, row)
  def relay(i, row) = hop(i, row)
  def pk(i) = i + 1
  def read(i) = @t[i][i]
end
bl = BlockLambda.new
put_on = ->(i, row) { bl.hop(i, row) }
put_on.call(0, bl.method(:pk))
put_on.(1, "xyz")
p bl.read(0), bl.read(1)
class BlockCopied
  def initialize = @t = [nil] * 2
  def keep_blockcopied(i, row) = @t[i] = row
  def hop(i, row) = keep_blockcopied(i, row)
  def relay(i, row) = hop(i, row)
  def pk(i) = i + 1
  def read(i) = @t[i][i]
end
bc = BlockCopied.new
[[0, bc.method(:pk)], [1, "xyz"]].each { |i, row| x = row; bc.relay(i, x) }
p bc.read(0), bc.read(1)
class BlockArm
  def initialize = @t = [nil] * 2
  def keep_blockarm(i, row) = @t[i] = row
  def hop(i, row) = keep_blockarm(i, row)
  def relay(i, row) = hop(i, row)
  def pk(i) = i + 1
  def read(i) = @t[i][i]
end
ba = BlockArm.new
[[0, ba.method(:pk)], [1, "xyz"]].each { |i, row| ba.relay(i, i > 5 ? nil : row) }
p ba.read(0), ba.read(1)

# a lambda handed through relays: what it answers is not proven
class LambdaRows
  def initialize = @t = [nil] * 2
  def keep_lambdarows(i, row) = @t[i] = row
  def hop(i, row) = keep_lambdarows(i, row)
  def relay(i, row) = hop(i, row)
  def pk(i) = i + 1
  def read(i) = @t[i][i]
end
lr = LambdaRows.new
lr.relay(0, lr.method(:pk))
lr.relay(1, ->(i) { "xyz"[i] })
p lr.read(0), lr.read(1)

# a Method of a String-answering method, copied from a block parameter
class MethodCopied
  def initialize = @t = [[1, 2], nil]
  def keep_copied(i, row) = @t[i] = row
  def text(i) = "v#{i}"
  def read(i) = @t[i][i]
end
mc = MethodCopied.new
mc.method(:text).then { |row| x = row; mc.keep_copied(1, x) }
p mc.read(0), mc.read(1)

# a program's dig, which Hash#dig calls with what it holds
class DigRows
  def initialize = @t = [[1, 2], nil]
  def dig(i, row) = @t[i] = row
  def read(i) = @t[i][i]
end
dr = DigRows.new
dr.dig(0, [3, 4])
{"row" => dr}.dig("row", 1, "str")
p dr.read(0), dr.read(1)

# a caller's ivar read two relays away: its writes are not proven
class IvarRows
  def initialize = @t = [nil] * 2
  def keep_ivar(i, row) = @t[i] = row
  def hop(i, row) = keep_ivar(i, row)
  def relay(i, row) = hop(i, row)
  def read(i) = @t[i][i]
end
class IvarSource
  def initialize(r) = @r = r
  def go(t, i) = t.relay(i, @r)
end
ir = IvarRows.new
ir.relay(0, [1, 2])
IvarSource.new("xyz").go(ir, 1)
IvarSource.new([3])
p ir.read(0), ir.read(1)

# a program eql?, which uniq calls with what the Array holds
class EqlRows
  def initialize = @t = [nil] * 2
  def keep_eql(a, row) = @t[a] = row
  def h0(a, row) = keep_eql(a, row)
  def h1(a, row) = h0(a, row)
  def read(a) = @t[a][a]
end
$eql_rows = EqlRows.new
class EqlKey
  def hash = "xyz".hash
  def eql?(o) = $eql_rows.h1(1, o)
end
$eql_rows.h1(0, [5, 6])
["xyz", EqlKey.new].uniq
p $eql_rows.read(0), $eql_rows.read(1)

# a block's local stored directly and also handed through relays: the
# direct store's verdict is not reused for the relayed table
class TwoTables
  def initialize; @a = [nil] * 2; @b = [nil] * 2; end
  def pk(i) = i + 1
  def keep_two(i, row) = @b[i] = row
  def h0(i, row) = keep_two(i, row)
  def h1(i, row) = h0(i, row)
  def fill
    [[0, method(:pk)], [1, "xyz"]].each { |i, row| x = row; @a[i] = x; h1(i, x) }
  end
  def rb(i) = @b[i][i]
end
tt = TwoTables.new
tt.fill
p tt.rb(0), tt.rb(1)

# a row that Marshal.load hands a program marshal_load
class MarshalRows
  def initialize = @t = [nil] * 2
  def pk(i) = i + 1
  def keep_m(i, row) = @t[i] = row
  def m0(i, row) = keep_m(i, row)
  def m1(i, row) = m0(i, row)
  def read(i) = @t[i][i]
end
$marshal_rows = MarshalRows.new
$marshal_rows.m1(0, $marshal_rows.method(:pk))
class MarshalSource
  def marshal_dump = "xyz"
  def marshal_load(row) = $marshal_rows.m1(1, row)
end
Marshal.load(Marshal.dump(MarshalSource.new))
p $marshal_rows.read(0), $marshal_rows.read(1)

# two setters that relay to each other: a local walked in the setter and
# in a caller keeps no shared verdict, so @b's String row reads as a String
class CrossRows
  def initialize
    @a = [nil] * 8
    @b = [nil] * 8
  end
  def a_put(i, row)
    lv = row
    [["s", "q"], [7, 8]].each { |z| lv = z if i == 3 && z[0] == "s" }
    @a[i] = lv
    b_put(i + 1, lv) if i < 4
  end
  def b_put(i, r2)
    y = r2
    @b[i] = y
    a_put(i + 1, y) if i < 2
  end
  def ga(i, j) = @a[i][j]
  def gb(i, j) = @b[i][j]
end
cr = CrossRows.new
cr.a_put(0, [1, 2])
cr.a_put(3, [5, 6])
p cr.ga(0, 0), cr.gb(1, 1), cr.gb(4, 0)
