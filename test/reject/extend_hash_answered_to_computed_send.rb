# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 9, here it is answered by `get`, which this may call by a name known only when it runs
# A send of a computed name may answer the extended Hash.
module M
  def hi = 1
end
class C
  def initialize
    @h = { a: 1 }
    @h.extend M
  end
  def get = @h
end
[:get].each { |m| p C.new.public_send(m).hi }
