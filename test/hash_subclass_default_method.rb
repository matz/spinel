# Hash#[] on a subclass that writes its own `default` asks it for a missing key
class Hundred < Hash
  def default(k = nil) = 100
  def get(k) = self[k]
end
h = Hundred.new
h[:a] = 1
p h[:a], h[:b], h.get(:c), h.fetch(:a), h.fetch(:z, 0), h.default, h.size
h[:x] += 1
h[:y] ||= 3
p h
class Named < Hash
  def default(k) = "d#{k}"
end
p Named.new[:b], Named.new["x"], Named.new.key?(:b)
class Memo < Hash
  def default(k = nil) = k ? (self[k] = k.to_s * 2) : nil
end
m = Memo.new
p m[:ab], m
class Fallback < Hash
  def default(k = nil) = super || 5
end
p Fallback.new[1], Fallback.new(3)[1]
class Strs < Hash
  def [](k) = super(k.to_s)
  def default(k = nil) = "no #{k}"
end
s = Strs.new
s["a"] = 1
p s[:a], s[:b]
class A < Hash; end
class B < A
  def default(k = nil) = 7
end
class C < B
  def default(k = nil) = super + 1
end
[A.new, B.new, C.new, {}, [4, 5]].each { |x| p x[1] }
class NoKey < Hash
  def default = 7
end
begin
  NoKey.new[1]
rescue ArgumentError => e
  puts e.message
end
p NoKey.new.default, Hundred.instance_methods(false).sort
class Plain < Hash; end
p Plain.new(5)[1], Plain.new { |_, k| k * 2 }[4]
# (a super in a `[]` above or below the class that writes it)
class Up < Hash
  def [](k) = super(k)
end
class UpChild < Up
  def default(k = nil) = 7
end
class UpPlain < Up; end
p UpChild.new[:x], Up.new[:x], Up.new(3)[:x], UpPlain.new(4)[1], [Up.new, UpChild.new, {}].map { |x| x[1] }
class Down < Hash
  def default(k = nil) = 1
end
class DownChild < Down
  def [](k) = [super(k)]
end
class DownLeaf < DownChild
  def default(k = nil) = 2
end
p DownChild.new[:x], Down.new[:x], DownLeaf.new[:x], [Down.new, DownChild.new, DownLeaf.new].map { |x| x[0] }
class OwnRef < Hash
  def default(k = nil) = 7
  def __hash_ref(k) = 99
end
p OwnRef.new[:x], OwnRef.new.__hash_ref(:x), OwnRef.instance_methods(false).sort
