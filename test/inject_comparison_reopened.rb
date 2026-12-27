# A reopened Array's or Hash's own inject or reduce takes the operator.
class Array
  def reduce(op) = [:mine, op]
end
class Hash
  def inject(op) = op
end
p [1, 2].reduce(:==), [1, 2].inject(:==), (1..2).reduce(:==)
p({a: 1}.inject(:==))
p [4, 6].reduce(:gcd), [4, 6].inject(:gcd)
