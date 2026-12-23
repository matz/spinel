# spinel: reject-unsupported: here it is the value of a block
# A tap of the program answers its block, as the builtin does not.
module M
  def size = 99
end
class Object
  def tap = yield
end
h = { a: 1 }
h.extend(M)
o = 5.tap { h }
p o.size
