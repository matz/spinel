# A send by a name the run gives that may be :replace stores the other
# Hash's keys and values into a typed Hash, as `g.replace(other)` does:
# the receiver's Hash takes keys of another class.
class W
  def initialize(h) = @h = h
  def to_hash = @h
end
name = ARGV.empty? ? :replace : :itself
g = { a: 1 }
g.send(name, W.new({ "k" => 2 }))
p g
h = { a: 1 }
h.send(name, { 3 => 2.5 })
p h, h[3]
x = { "s" => :v }
j = { b: 2 }
j.public_send(name, x)
p j
class K
  def initialize = @g = { a: 1 }
  def r(m) = @g.send(m, { [1] => 2 })
  def g = @g
end
k = K.new
k.r(name)
p k.g
