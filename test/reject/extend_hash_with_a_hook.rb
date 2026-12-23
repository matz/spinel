# spinel: reject-unsupported: Object#extend is not supported on a Hash with M: the module defines a hook of extend
# The hook would not run.
module M
  def self.extended(o) = puts("on")
  def hi = 1
end
h = { a: 1 }
h.extend M
p h.hi
