# spinel: reject-unsupported: unsupported call
# Proc#binding replaced by attr_reader: CRuby calls the reader's nil, so the call is no proc
class Proc; attr_reader :binding; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
