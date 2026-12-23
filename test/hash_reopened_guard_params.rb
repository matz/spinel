# A hash with parameters in a guard class: the class's own values run it.
class Rational
  def hash(*a, k: 1) = 5 + a.size + k
end
p 1r.hash, 2r.hash
p [1r, 2r][ARGV.size].hash
