# spinel: reject-unsupported: unsupported call
# Binding#eval undefined by a computed name: CRuby raises, so the call is no proc
[:eval].each { |n| Binding.send(:undef_method, n) }
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g { 1 }
