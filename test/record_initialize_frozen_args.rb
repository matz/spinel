# The arguments of a record's super run before a frozen receiver refuses it.
def say(x)
  puts "say #{x}"
  x
end
D = Data.define(:a, :b) do
  def initialize(a:, b: 2) = super(a: say(a), b: say(b))
end
d = D.new(a: 1)
begin
  d.send(:initialize, a: 3)
rescue => e
  puts "#{e.class}: #{e.message}"
end
S = Struct.new(:x, :y) do
  def initialize(x, y = 5) = super(say(x), say(y))
end
s = S.new(1).freeze
begin
  s.send(:initialize, 7)
rescue => e
  puts "#{e.class}: #{e.message}"
end
R = Struct.new(:x, :y) do
  def initialize(*a) = super(*a.map { |v| say(v) })
end
r = R.new(1, 2).freeze
begin
  r.send(:initialize, 7, 8)
rescue => e
  puts "#{e.class}: #{e.message}"
end
p d, s, r
class Sub < Struct.new(:x, :y)
  def initialize(x, **o)
    z = super(say(x), y: say(2), **o)
    p z.class
  end
end
u = Sub.new(4)
p u
u.freeze
begin
  u.send(:initialize, 6, k: say(1))
rescue => e
  puts "#{e.class}: #{e.message}"
end
