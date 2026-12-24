# A builtin class method called with keyword pairs on a value that may hold
# the class answers as on the constant, its visibility too.
k = [Hash, 1][0]
h = k.new(capacity: 4)
h[:a] = 1
p h
t = [Time, 1][0]
p t.now(in: "+09:00").utc_offset
p t.at(0, in: "UTC").year
class Pt
  def initialize(x:, y: 2) = (@x, @y = x, y)
  def to_s = "#{@x},#{@y}"
end
c = [Pt, 1][0]
puts c.new(x: 1)
o = { k: 4 }
p k.new(**o).class rescue p $!.class
class Array
  private_class_method :new
end
a = { k: Array, j: :emi }[:k]
begin
  a.new(3, capacity: 4)
  puts "made"
rescue NoMethodError => e
  p e.name
end
