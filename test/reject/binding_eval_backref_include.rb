# spinel: reject-unsupported: unsupported call
# a module included in Proc may replace binding
module M
  def extra = 1
end
Proc.include(M)
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g { 1 }
