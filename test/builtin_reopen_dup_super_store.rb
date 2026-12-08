# A store into the copy a reopened Hash#dup or Array#dup takes from its
# builtin (`r = super`, or `dup` in another method) widens the callers' values.
class Hash
  def dup
    r = super
    r[:tag] = true
    r
  end
end

class Array
  def dup
    r = super
    r << :tag
    r
  end

  def tagged
    r = dup
    r << "t"
    r
  end
end

h = {"s" => 1}
p h.dup
p h
e = {}
p e.dup
p({}.dup)
a = [1, 2]
p a.dup
p a
p [].dup
p [3].tagged
