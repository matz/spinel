# Where the program changes MatchData's to_a, Array() of a MatchData does not
# take the builtin captures: with to_a undefined, it wraps the MatchData.
class MatchData
  undef_method :to_a
end
m = "ab".match(/(a)/)
p Array(m).size
p Array(m).map(&:class)
x = [m, 1][ARGV.size]
p Array(x).size
