# spinel: reject-unsupported: unsupported call
# Proc#binding made private through an Array: CRuby raises, so the call is no proc
class Proc; private [:binding]; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
