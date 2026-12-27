# An object that a marshal_dump or the dump itself makes is freed after
# it is written, unless the dump keeps it: the next one at its address was
# written as a link to it.
class Pair
  attr_reader :v
  def initialize(n) = @n = n
  def marshal_dump = [@n, "s#{@n}"]
  def marshal_load(a) = @v = a
end

class Table
  attr_reader :v
  def initialize(n) = @n = n
  def marshal_dump = { n: @n, t: "t#{@n}" }
  def marshal_load(h) = @v = h
end

class Big
  attr_reader :v
  def initialize(n) = @n = n
  def marshal_dump = 2**80 + @n
  def marshal_load(i) = @v = i
end

class Spans
  attr_reader :r, :t
  def initialize(n)
    @r = n..n + 1
    @t = "i#{n}"
  end
end

class Nested
  attr_reader :v
  def initialize(n) = @n = n
  def marshal_dump = Marshal.dump([Pair.new(@n), "z#{@n}"])
  def marshal_load(s) = @v = Marshal.load(s)
end

class Stops
  def initialize(n) = @n = n
  def marshal_dump
    raise "stop at #{@n}" if @n == 40
    [@n, "r#{@n}"]
  end
  def marshal_load(a) = @n = a
end

n = 2000
a = Marshal.load(Marshal.dump(Array.new(n) { |i| Pair.new(i) }))
p a.each_with_index.count { |x, i| x.v != [i, "s#{i}"] }
b = Marshal.load(Marshal.dump(Array.new(n) { |i| Table.new(i) }))
p b.each_with_index.count { |x, i| x.v != { n: i, t: "t#{i}" } }
c = Marshal.load(Marshal.dump(Array.new(n) { |i| Big.new(i) }))
p c.each_with_index.count { |x, i| x.v != 2**80 + i }
e = Marshal.load(Marshal.dump(Array.new(n) { |i| Spans.new(i) }))
p e.each_with_index.count { |x, i| x.r != (i..i + 1) || x.t != "i#{i}" }
f = Marshal.load(Marshal.dump(Array.new(n) { |i| Nested.new(i) }))
p f.each_with_index.count { |x, i| x.v[0].v != [i, "s#{i}"] || x.v[1] != "z#{i}" }

# a dump that a marshal_dump ends, and dumps in threads
5.times do
  Marshal.dump(Array.new(60) { |i| Stops.new(i) })
rescue RuntimeError => ex
  puts ex.message
end
ts = Array.new(4) do |t|
  Thread.new do
    r = Marshal.load(Marshal.dump(Array.new(500) { |i| Pair.new(i + 1000 * t) }))
    r.each_with_index.count { |x, i| x.v != [i + 1000 * t, "s#{i + 1000 * t}"] }
  end
end
p ts.map(&:value)

# an object written twice is still one object
s = "one"
g = Marshal.load(Marshal.dump([s, [s], s]))
p g[0].equal?(g[2]), g[0].equal?(g[1][0])
