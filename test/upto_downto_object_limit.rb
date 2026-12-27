# Integer#upto and #downto stop where the limit's own comparison says, so an
# object that answers coerce bounds them exactly, fraction included.
class Tick
  include Comparable
  attr_reader :v

  def initialize(v) = @v = v
  def coerce(other) = [Tick.new(other), self]
  def <=>(other) = @v <=> (other.is_a?(Tick) ? other.v : other)
  def inspect = "Tick(#{@v})"
end

class Plain
end

def try
  p yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

3.downto(Tick.new(1.5)) { |i| p i }
1.upto(Tick.new(2.5)) { |i| p i }
5.upto(Tick.new(2)) { |i| p i }
-3.upto(Tick.new(-1.5)) { |i| p i }
-1.downto(Tick.new(-3)) { |i| p i }

p 3.downto(Tick.new(1.5)).to_a
p 1.upto(Tick.new(2.5)).map { |i| i * 2 }
p 1.upto(Tick.new(2.5))
3.downto(Tick.new(1.5)).each_with_index { |x, i| p [x, i] }

# no end in reach, and one far from 0
p 1.upto(Tick.new(Float::INFINITY)).first(2)
1.downto(Tick.new(-Float::INFINITY)) { |i| p i; break if i < -1 }
big = 1_000_000_000
p big.upto(Tick.new(big + 2.5)).to_a
p (big + 3).downto(Tick.new(big + 0.5)).to_a

# out of a mixed Array, and with a boxed receiver
[Tick.new(1.5), 2, 2.5, 3r / 2].each do |lim|
  3.downto(lim) { |i| p i }
  p 1.upto(lim).to_a, 3.downto(lim).map { |i| i }
end
x = [3, "a"][0]
x.downto(Tick.new(1.5)) { |i| p i }
p x.downto(Tick.new(1.5)).to_a
y = [Tick.new(4.5), 1][0]
x.upto(y) { |i| p i }

# an object that cannot be compared
try { 3.downto(Plain.new) { |i| p i } }
try { 1.upto(Plain.new).to_a }
try { 1.upto([Plain.new, 1][0]) { |i| p i } }
