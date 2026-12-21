# An Array a method stores in a class variable and then pushes a value of
# another kind through it is the caller's Array: the caller sees the push.

class H
  def keep(a) = (@@h = a; @@h << 1)
  def self.put(a) = (@@g = a; @@g << "s")
  def once(a) = (@@o ||= a; @@o << :x)
  def keep_hash(h) = (@@m = h; @@m[:k] = "v")
end
buf = [0.0]
H.new.keep(buf)
p buf, buf.size
ints = [1, 2]
H.put(ints)
p ints
fl = [1.5]
H.new.once(fl)
p fl
hh = {a: 1}
H.new.keep_hash(hh)
p hh
class KwKeep
  def self.keep(a:) = (@@x = a; @@x << :x; 0)
end
kv = [0.0]
KwKeep.keep(a: kv)
p kv
