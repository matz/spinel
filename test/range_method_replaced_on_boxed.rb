# a Range's replaced method answers for a Range held in a boxed value, and the others keep theirs
class Range
  def min(*) = :min
  def max(*) = :max
  def sum(*) = :sum
  def first(*) = :first
  def last(*) = :last
  def to_a = :to_a
end

r = [(1..5), [3, 4]][ARGV.size]
p r.min, r.max, r.sum, r.first, r.last, r.to_a
p r.min(2), r.first(2), r.sum(1)
a = [(1..5), [3, 4]][ARGV.size + 1]
p a.min, a.max, a.sum, a.first, a.last, a.to_a
s = [("a".."c"), 1][ARGV.size]
p s.min, s.first, s.to_a
def lo(x) = x.min
p lo(1..2), lo([7, 6])
