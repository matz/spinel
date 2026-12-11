# spinel: reject-unsupported: (CallNode `bstamp`)
# A def under an `if` may replace a nested reopen's method at a time only
# the run knows. The copy of the nested reopen's method would answer
# :first where CRuby answers :branch, so the call on a Bignum is refused.
module Scope
  class ::Integer
    def bstamp = :first
  end
end
unless ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
  class Integer
    def bstamp = :branch
  end
end
p (2**70).bstamp
