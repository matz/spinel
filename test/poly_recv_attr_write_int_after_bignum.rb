# An attribute written with a Bignum and then an Integer, through a
# receiver that may be an Integer or the object: the second write widens
# the Integer into the field.
class Acc
  attr_accessor :n
end
a = Acc.new
a = [1, a].last
a.n = 2**70
a.n = 3
p a.n
p a.n + 1
p a.n.class
x = (a.n = 4)
p x
p a.n
a.send(:n=, 5)
p a.n
a.n = 2**65
p a.n
