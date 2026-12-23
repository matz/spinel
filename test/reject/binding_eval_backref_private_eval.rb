# spinel: reject-unsupported: unsupported call
# Binding#eval made private: CRuby raises, so the call is no proc
class Binding; private :eval; end
p proc { 1 }.binding.eval("proc { |m| $~ = m }")
