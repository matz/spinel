# spinel: reject-unsupported: unsupported call
# nil has a binding of its own here, which a method given no block calls, so the call is not rewritten
class FakeB
  def eval(s) = :fake
end
class NilClass
  def binding = FakeB.new
end
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g
g { }
