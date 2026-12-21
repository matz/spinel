# a write of an Integer through a writer, on a receiver that may be another
# kind, into a field an earlier write made a Bignum

class Acc
  attr_accessor :n
end
a = Acc.new
a = [1, a].last
a.n = 2**70
a.n = 3
p a.n
a.n = 2**65 + 1
p a.n
a.send(:n=, 4)
p a.n

class Box
  attr_writer :v
  def v = @v
end
b = [:x, Box.new].last
b.v = 5
b.v = 10**30
b.v = 6
p b.v

