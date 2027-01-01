def predicates(n)
  [n.even?, n.odd?, n.zero?]
end

[-3, -2, 0, 1, 2, 2**80, -(2**80 + 1)].each { |n| p predicates(n) }

class Integer
  def even? = :even
  def odd? = :odd
  def zero? = :zero
end
p predicates(2)
