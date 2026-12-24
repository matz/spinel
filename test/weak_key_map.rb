# ObjectSpace::WeakKeyMap: keys compared by eql? and hash, getkey returns the
# key last stored, and a key that is never collected is refused.
m = ObjectSpace::WeakKeyMap.new
k = +"k"
p(m[k] = 1)
p m[k], m[+"k"], m.key?(+"k"), m.key?("z")
p m.getkey(+"k").equal?(k), m.getkey("z")
k2 = +"k"
m[k2] = 2
p m.getkey("k").equal?(k2), m["k"]

[1, 1.5, :a, nil, true, 2**70].each do |x|
  m[x] = 1
  puts "stored"
rescue ArgumentError => e
  puts e.message
end
p m[1], m.key?(:a), m.getkey(nil), m.delete(true)

p m.delete("k"), m.delete("k"), m.delete("z") { |x| "no #{x}" }
m[k] = 3
p m.clear.equal?(m), m.key?(k), m.getkey(k)
p m.inspect.sub(/0x\h{16}/, "X")

class Leases < ObjectSpace::WeakKeyMap
  def lease(key) = self[key] ||= "lease of #{key}"
end
l = Leases.new
p l.lease("a"), l.lease("a"), l.key?("a")
p l.class.superclass, Leases.ancestors.include?(ObjectSpace::WeakKeyMap)

# a key is filed under the hash it had when stored
m = ObjectSpace::WeakKeyMap.new
k = +"a"
m[k] = 1
k << "b"
p m["a"], m.key?("a"), m.getkey("a"), m["ab"], m[k]

# dup and clone give an empty map, and leave the map as it was
k = +"d"
m[k] = 1
d = m.dup
p d[k], d.key?(k), m.clone.key?(k)
d[k] = 5
p m[k], d[k]

class Named < ObjectSpace::WeakKeyMap; end
p Named.new.inspect.sub(/0x\h{16}/, "X")

# a class, an Array, and an object with its own eql? and hash as keys
Point = Struct.new(:x)
class Id
  attr_reader :n
  def initialize(n) = @n = n
  def hash = n.hash
  def eql?(other) = other.is_a?(Id) && other.n == n
end
m = ObjectSpace::WeakKeyMap.new
m[String] = :class
a = [1, 2]
m[a] = :array
m[Point.new(1)] = :struct
m[Id.new(7)] = :id
p m[String], m[Integer], m[[1, 2]], m[Point.new(1)], m[Id.new(7)], m[Id.new(8)]
p m.delete(String), m.key?(String), m.inspect.sub(/0x\h{16}/, "X")

# a frozen map takes a store, delete and clear, as CRuby's does
m = ObjectSpace::WeakKeyMap.new
k = +"f"
m[k] = 1
m.freeze
m[k] = 2
p m[k]
p m.delete(k), m.key?(k), m.clear.equal?(m), m.frozen?
p ObjectSpace::WeakKeyMap.instance_methods(false).include?(:__find)
