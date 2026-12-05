# spinel: reject-unsupported: (CallNode `lstamp`)
# A lambda runs when it is called, ahead of or after a later reopen that
# replaces the method. Its call on a Bignum would take one version where
# CRuby takes the one defined when the call runs, so the call is refused.
module First
  class ::Integer
    def lstamp = :v1
  end
end
look = -> { (2**70).lstamp }
p look.call
module Second
  class ::Integer
    def lstamp = :v2
  end
end
p look.call
