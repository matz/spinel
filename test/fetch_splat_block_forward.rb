# Hash#fetch and Array#fetch handed a splat of a length the run gives and
# the method's own block: each count takes the block a missing key calls,
# directly and through a send by a name the run gives.

H = { a: 1, b: 2 }

def hf(*a, &b) = H.fetch(*a, &b)
p hf(:a)
p hf(:z, 0)
p hf(:z) { |k| k.to_s * 2 }
begin
  hf(:z)
rescue KeyError => e
  puts e.message
end
begin
  hf
rescue ArgumentError => e
  puts e.message
end

def af(*a, &b) = [10, 20, 30].fetch(*a, &b)
p af(1)
p af(9, -1)
p af(9) { |i| i * 100 }

def hs(m, *a, &b) = H.__send__(m, *a, &b)
p hs(:fetch, :b)
p hs(:fetch, :z, 0)
p hs(:fetch, :z) { |k| k.to_s * 2 }
p hs(:dig, :a)
p hs(:size)

class Store
  def initialize = @h = { "x" => 1 }
  def fetch(*args, &block) = @h.fetch(*args, &block)
end
s = Store.new
p s.fetch("x")
p s.fetch("y", 2)
p s.fetch("y") { |k| k + "!" }
