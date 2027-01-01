# `k[...]` where k comes out of a list of classes: an Array or Hash subclass
# builds one of its own, by Array's or Hash's `[]`, without its initialize.
# Only Array and Hash themselves did, and a subclass had no method `[]`.
class Names < Hash
  attr_accessor :note

  def initialize(*)
    puts "never"
    super()
  end

  def tag = [:names, size]
end

class Row < Array
  def tag = [:row, size]
end

class Wide < Row; end

class Own
  def self.[](*list, **opts) = [:own, list, opts]
end

Pair = Struct.new(:a, :b)

[Hash, Names].each do |k|
  h = k[a: 1, "b" => 2]
  p h.class, h, k[{ c: 3 }], k[:d, 4], k[[[1, 2], [3, 4]]]
end
[Names, Row, Wide].each { |k| x = k[[1, 2]] rescue next; p x.class, x.tag, x }
[Array, Row].each { |k| p k[1, 2], k["x", nil], k[], k[a: 1] }

opts = { a: 1 }
[Hash, Names].each { |k| p k[**opts], k[b: 2, **opts] }

# Beside Dir, whose `[]` takes patterns.
p [Row, Array, Dir].map { |k| k == Dir ? k["/none/*"] : k[a: 1] }

# The arguments run once, whichever class it is.
def noisy = (puts "noisy"; 1)
[Row, Array].each { |k| p k[noisy] }

# Beside classes with a `[]` of their own, and values an index reads.
[Row, Own, Pair, Array, [7, 8], { 0 => :zero }, "str"].each { |k| p k[0] }

def make(k) = k[1, 2]
p make(Row).class, make(Array).class, make(Own), make([1, 2, 3])

begin
  [Row, Object].each { |k| p k[1] }
rescue NoMethodError => e
  puts e.message
end
