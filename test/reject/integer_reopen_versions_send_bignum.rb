# spinel: reject-unsupported: (CallNode `nstamp`)
# A send by a name the run builds may call the def ahead of a later reopen
# that replaces the method. Its call on a Bignum would take the later
# version where CRuby takes the earlier one, so the call is refused.
class Integer
  def nstamp = :v1
end
def nlook = (2**70).nstamp
n = "nlo" + "ok"
p send(n)
class Integer
  def nstamp = :v2
end
p nlook
