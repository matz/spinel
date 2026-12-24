# Kernel#Hash of an object whose #to_hash takes only optional parameters
# calls it with their defaults
class H
  def to_hash(x = 1) = { a: x }
end
class Hk
  def to_hash(x = 1, y: 2) = { a: x, b: y }
end
class Hr
  def to_hash(*r, **o) = { n: r.size + o.size }
end
class Hb
  def to_hash(x = 3, &blk) = { c: x }
end
p Hash(H.new)
p Hash(Hk.new)
p Hash(Hr.new)
p Hash(Hb.new)
h = Hash(H.new)
h[:z] = 9
p h
p Hash([H.new, 1][0])

# a default that reads the object
class Rd
  def initialize(v) = @v = v
  def to_hash(x = @v) = { a: x }
end
p Hash(Rd.new(3))
