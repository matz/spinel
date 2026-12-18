# include? and index on an Array held boxed compare each element with the
# Rational, and an Integer or a Float hands the comparison to the Rational's
# own ==, which the program reopened.
class Rational
  def ==(o) = false
end
p [1, 2].include?(2r)
b = [1, 2]
b = nil if ARGV.size > 99
p b.include?(2r)
p b.index(2r)
c = [[1, 2], "s"][0]
p c.include?(2r)
p({ k: [1.0, 2.0], j: nil }[:k].include?(2r))
d = [2r, 3]
d = nil if ARGV.size > 99
p d.include?(2r)
p d.index(3)
