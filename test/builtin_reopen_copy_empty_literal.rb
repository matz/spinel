# A reopened Hash#dup or Array#clone answers for an empty literal receiver too
# (`{}.dup`, `[].clone`), as it does for a variable holding one.
class Hash
  def dup
    r = super
    r["d"] = 1
    r
  end
end
class Array
  def clone
    r = super
    r << 7
    r
  end
end
h = {}
p h.dup
p({}.dup)
q = {}.dup
p q
p [].clone, [1].clone
