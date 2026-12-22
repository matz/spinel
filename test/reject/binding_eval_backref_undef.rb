# spinel: reject-unsupported: unsupported call
# Proc#binding undefined: CRuby raises, so the call is no proc
class Proc; undef_method :binding; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
