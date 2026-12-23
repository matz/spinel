# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 10, here it is extended with another module as well
# One mark stands for one module.
module M
  def hi = 1
end
module N
  def lo = 2
end
h = { a: 1 }
h.extend M
h.extend N
p h.hi, h.lo
