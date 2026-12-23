# spinel: reject-unsupported: unsupported call
# Binding#eval undefined: CRuby raises, so the call is no proc
class Binding; undef eval; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
