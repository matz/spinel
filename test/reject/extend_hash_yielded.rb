# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 8, here it is yielded to a block
# A block's parameter is not followed.
module M
  def hi = 1
end
def each_one(h) = yield(h)
h = { a: 1 }
h.extend M
each_one(h) { |x| p x.hi }
