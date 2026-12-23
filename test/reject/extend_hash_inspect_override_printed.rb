# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 7, here it is an argument of `p`, which may call the module's inspect
# p would write the plain Hash's text.
module M
  def inspect = "M"
end
h = { a: 1 }
h.extend M
p h
