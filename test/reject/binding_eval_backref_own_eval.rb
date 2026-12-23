# spinel: reject-unsupported: unsupported call
# another class defines eval: the call keeps its own dispatch
class Ev
  def eval(src) = src
end
def g(&b) = b.binding.eval("proc { |m| $~ = m }")
p g { 1 }
