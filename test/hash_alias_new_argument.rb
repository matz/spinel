# A call passed directly to another method has no local writes to
# determine its Hash layout. A constant alias still names Hash.
H = Hash
module Store
  Lookup = Hash
end

def read(h = H.new(8))
  p h[:missing]
end

read
read(H.new(7))
read(H.new(capacity: 3))
read(Store::Lookup.new(p(6), capacity: p(2)))
begin
  read(H.new(unknown: 1))
rescue ArgumentError
  p :keyword
end
begin
  read(Store::Lookup.new(p(1), p(2)))
rescue ArgumentError
  p :arity
end
p H.new(6)
read(Store::Lookup.new(5))
p Store::Lookup.new(4).default
p Store::Lookup.new { |_, key| key }[:missing]

def build = Store::Lookup.new(3)
p build[:missing]

class Factory
  def new(n) = n + 1
end
module Local
  Hash = Factory.new
  p Hash.new(8)
end

begin
  H.new(unknown: 1, &(puts(:block); nil))
rescue ArgumentError => error
  puts error.message
end
