# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 7, here it goes into an Array or a Hash
# An extended Hash read back out of an Array would answer as a plain one.
module M
  def hi = 1
end
h = { a: 1 }
h.extend M
list = [h]
p list[0].hi
