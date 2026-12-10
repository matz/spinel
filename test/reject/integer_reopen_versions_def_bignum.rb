# spinel: reject-unsupported: (CallNode `vstamp`)
# A def runs when it is called, ahead of or after a later reopen that
# replaces the method. Its call on a Bignum would take one version where
# CRuby takes the one defined when the call runs, so the call is refused.
module First
  class ::Integer
    def vstamp = :v1
  end
end
def look = (2**70).vstamp
p look
module Second
  class ::Integer
    def vstamp = :v2
  end
end
p look
