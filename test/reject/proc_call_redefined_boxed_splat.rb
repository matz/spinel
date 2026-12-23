# spinel: reject-unsupported: a splat into `call` on a value of more than one type, where the program redefines Proc#call
# A splat into a boxed `call`, with Proc#call redefined.
class Proc
  def call(*a) = a.sum
end
b = [proc { 0 }, 1][0]
a = [3, 4]
p b.call(*a)
