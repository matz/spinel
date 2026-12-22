# spinel: reject-unsupported: unsupported call
# the String's proc is the program's own method: CRuby calls it, so the call is no proc
class Object
  def proc = 1
end
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g { 1 }
