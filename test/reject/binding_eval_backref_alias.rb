# spinel: reject-unsupported: unsupported call
# Binding#eval replaced by an alias: CRuby calls the other method, so the call is no proc
class Binding; alias eval receiver; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
