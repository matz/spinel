# spinel: reject-unsupported: unsupported call
# a method that makes a block passes its own on to a boxed value whose method_missing forwards it
class Wrap
  def method_missing(n, *a, &q) = [1].public_send(n, *a, &q)
  def respond_to_missing?(n, all = false) = true
end
def m(x, &b)
  k = proc { 1 }
  x.map(&b)
end
m([1]) { 1 }
m(Wrap.new) { 1 }
p proc { 1 }.binding.eval("proc { |v| $~ = v }")
