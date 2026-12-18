class K
  attr_accessor :code
  def initialize(c) = @code = c
  def hash = code
  def eql?(o) = o.is_a?(K) && code == o.code
end
k = K.new(1)
h = { k => nil, K.new(5) => 2 }
k.code = 2
p h.compact!.size, h.keys.map(&:code)
class Boom
  def hash
    raise "boom" if $boom
    7
  end
end
b = Boom.new
h2 = { b => 1, x: nil, y: 3 }
$boom = true
p h2.compact!.size, h2.key?(:y)
$boom = false
p h2[b], h2[:y]
h3 = Hash.new(9)
h3[:a] = nil; h3[:b] = 1; h3[:c] = nil; h3[:d] = 2
p h3.compact!, h3[:zz], h3.keys
h3[:e] = 5
p h3, h3[:b], h3.fetch(:d)
big = {}
3_000.times { |i| big[i] = i.even? ? nil : i }
p big.compact!.size, big.first, big[2_999], big[2]
nils = {}
3_000.times { |i| nils["k#{i}"] = nil }
p nils.compact!.size
iv = { 1 => 2 }
iv[3] = nil
p iv.compact!, iv
p({ a: 1 }.compact!)
t = { "s" => nil, "t" => 1 }
p t.compact!, t["t"]
fv = { a: 1 }
p fv.fetch_values(:a, :b) { |key| fv[key] = 9; :blk }, fv
p({ 1 => nil }.fetch_values(1))

# select!, reject!, delete_if and keep_if read the Hash as the block left it
g = {x: nil, y: 1}
p g.delete_if { g.compact!; false }, g
g = {"a" => nil, "b" => 2}
p g.select! { g.compact!; true }, g
g = {x: 1, y: 2, z: 3}
p g.delete_if { |k, _| g.delete(:z) if k == :x; false }, g
g = {x: 1, y: 2}
p g.select! { |k, _| g[k] = 9 if k == :y; true }, g
g = {x: 1, y: 2}
p g.reject! { |k, v| g[:x] = 5 if k == :y; v > 1 }, g
g = {x: 1, y: 2}
p g.keep_if { |k, _| k == :x }, g.reject! { false }

# a frozen receiver raises FrozenError at the call
%i[select! filter! keep_if reject! delete_if].each do |m|
  n = 0
  p [m, ({a: 1}.freeze.public_send(m) { n += 1; true } rescue $!.class), ({}.freeze.public_send(m) { true } rescue $!.class), n]
end
