# Struct.new with keyword_init and Hash[...] called on a value that holds the
# builtin.
# Struct with keyword_init
def record(k) = k.new(:a, :b, keyword_init: true) { def sum = a + b }
r = record(Struct)
p r.new(a: 1, b: 2).sum, r.new(a: 1, b: 2)
begin
  r.new(1, 2)
rescue ArgumentError => e
  puts e.message
end
def plain(k) = k.new(:a, keyword_init: false)
p plain(Struct).new(9).a

# Hash[...] with keywords, on a parameter and on an element
class Reads; def self.[](**k) = [:reads, k]; end
def pick(k) = k[a: 1]
kinds = [Hash, 1]
p pick(Hash), pick(Reads), pick(->(a:) { a + 1 }), kinds[0][a: 1]
h = Hash
p h[1, 2], h[[[3, 4]]], h[{ b: 2 }], h[c: 3], h[]
begin
  h[1, 2, 3]
rescue ArgumentError => e
  puts e.message
end

# a constant that holds the builtin
Table = Hash
Shape = Struct
p Table[1, 2], Table[a: 1], Shape.new(:q, keyword_init: true).new(q: 3).q

# a class with its own new takes the call
def twice(k) = k.new(:z, keyword_init: true)
p twice(Struct).new(z: 1).z
class Made; def self.new(*) = :made; end
p twice(Made)
