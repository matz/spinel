# A Method of a receiver no call or write types: the element of an
# empty Array, a parameter only a pattern's pin calls.
a = []
p a[0].method(:hash).call == nil.hash
p a[1].method(:nil?).call

class N
  def ===(x) = x.method(:==).call(4) ? :four : nil
end
n = N.new
p [(case 4; in ^n then :n; else :no; end), (case 1; in ^n then :n; else :no; end)]
