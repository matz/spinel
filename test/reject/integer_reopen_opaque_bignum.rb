# spinel: reject-unsupported: (CallNode `ostamp`)
# A def in a `class ::Integer` of a module body that reads the module's
# bare constant has no copy for a Bignum. A call after it on a Bignum
# would run the earlier def, so the call is refused.
class Integer
  def ostamp = :top
end
p((2**70).ostamp)
module OpaqueScope
  OTOKEN = :scoped
  class ::Integer
    def ostamp = OTOKEN
  end
end
p((2**70).ostamp)
