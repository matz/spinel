# spinel: int64
# upto and downto from an Integer past the word, to a limit that is an object,
# a boxed value or a Float: each value is compared with the limit as it is.
class Tick
  def initialize(n) = @n = n
  def coerce(other) = [other, @n]
end
class Bare; end

n = 2**70
p n.upto(Tick.new(n)).to_a
p n.upto(Tick.new(n + 2)).map { |x| x - n }
p n.upto(Tick.new(n - 1)).to_a
p n.upto(Tick.new(5)).to_a
p n.downto(Tick.new(n - 2)).to_a
p n.downto(Tick.new(n + 1)).to_a
p (-n).downto(Tick.new(-n - 1)).to_a
p (-n).upto(Tick.new(1 - n)).to_a

# a boxed limit
limits = [n + 1, "x", 5, (3 * n + 4) / 3r]
p n.upto(limits[0]).to_a
p n.upto(limits[2]).to_a
p n.upto(limits[3]).to_a
begin
  n.upto(limits[1]).to_a
rescue ArgumentError => e
  puts e.message
end
begin
  n.upto(Bare.new).to_a
rescue ArgumentError => e
  puts e.message
end

# a Float
p n.upto(1.1805916207174115e21).first
p n.upto(3.0).to_a

# an Enumerator kept in a variable is walked as far as it is read
e = n.upto(Tick.new(n + 2**40))
p e.next, e.next
e = n.downto(limits[3])
p e.to_a
e = n.upto(Tick.new(n + 1))
p e.next, e.next
begin
  e.next
rescue StopIteration
  puts "stop"
end

# a walk with a block whose limit is behind it yields nothing
seen = []
n.upto(Tick.new(3)) { |x| seen << x }
n.downto(Tick.new(n + 1)) { |x| seen << x }
n.upto(limits[2]) { |x| seen << x }
p seen

# and one with a value yields it, or raises where the counter cannot hold it
def walked(n, limit)
  seen = []
  n.upto(limit) { |x| seen << x }
  seen == [n, n + 1]
rescue RangeError
  seen.empty?
end
p walked(n, Tick.new(n + 1))
