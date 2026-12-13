# `a || b` and `a && b` box an operand typed as a base class by the class the
# object is: `(w || 1).tag` on a Gold held as a Coin carried Coin's class id
# and raised NoMethodError for a method only the subclass defines.
class Coin
end

class Gold < Coin
  def tag = "gold"
end

class Silver < Coin
  def tag = "silver"
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

w = mk(0)
p((w || 1).tag)
v = mk(1)
p((v || 1).tag)
p((1 && v).tag)
p((w || 1).class)
