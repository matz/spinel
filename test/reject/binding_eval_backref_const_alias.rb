# spinel: reject-unsupported: unsupported call
# Binding reached through another constant: CRuby raises, so the call is no proc
B = Binding
B.send(:undef_method, :eval)
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g { 1 }
