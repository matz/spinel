# A record's super in a block, with a splat, or beside a parameter of any name: its arguments run once, in order, before a
# frozen receiver refuses it.
def say(x)
  puts "say #{x}"
  x
end
S = Struct.new(:x, :y) do
  def initialize(x, y = 5)
    [1].each { super(say(x), say(y)) }
  end
end
s = S.new(1).freeze
p s
begin
  s.send(:initialize, 7)
rescue => e
  puts "#{e.class}: #{e.message}"
end
p s
D = Data.define(:a) do
  def initialize(a:)
    1.times { super(a: say(a)) }
  end
end
d = D.new(a: 1)
begin
  d.send(:initialize, a: 3)
rescue => e
  puts "#{e.class}: #{e.message}"
end
p d
A2 = Struct.new(:x, :y) do
  def initialize(__rsi_0) = super(__rsi_0 + 1, __rsi_0)
end
p A2.new(1)
B2 = Struct.new(:x, :y, :z) do
  def initialize(a) = super(*a, a.pop)
end
p B2.new([1, 2])
C2 = Data.define(:a, :b) do
  def initialize(h) = super(**h, b: h.delete(:a))
end
c = C2.allocate
c.send(:initialize, { a: 1 })
p c
D2 = Struct.new(:x, :y) do
  def initialize(x) = super(x, x += 1)
end
d = D2.new(1)
p d
d.send(:initialize, 5)
p d
