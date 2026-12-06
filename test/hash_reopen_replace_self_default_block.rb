class Hash
  def reverse_merge(o) = o.merge(self)
  def reverse_merge!(o) = replace(reverse_merge(o))
  def with_defaults!(o) = reverse_merge!(o)
  def take!(o) = replace(o)
  def take_copy!(o) = replace(o.dup)
end

# the receiver takes the other's default block with its pairs
h = { a: 1 }
h.reverse_merge!(Hash.new { |x, k| x[k] = [] })
p h[:x]
p h

h2 = { a: 1 }
h2.take!(Hash.new { |x, k| x[k] = k.to_s })
p h2[:y]
p h2

h3 = { "a" => 1 }
h3.take_copy!(Hash.new { |x, k| "no #{k}" })
p h3["q"]
p h3

# through another method of Hash that replaces
h4 = { 1 => 2 }
h4.with_defaults!(Hash.new { |x, k| k * 2 })
p h4[21]
p h4

# a default value, and a Hash with neither
h5 = { a: 1 }
h5.reverse_merge!(Hash.new(5))
p h5[:x]
h6 = { a: 1 }
h6.reverse_merge!({ b: 2 })
p h6
p h6[:x]

# a parameter's and an instance variable's Hash
def fill(g) = g.take!(Hash.new { |x, k| k.inspect })
h7 = { a: 1 }
fill(h7)
p h7[:z]

class Box
  def initialize = @h = { a: 1 }
  def fill = @h.reverse_merge!(Hash.new { |x, k| x[k] = 0 })
  def at(k) = @h[k]
  attr_reader :h
end
b = Box.new
b.fill
p b.at(:n)
p b.h
