# A program's own respond_to? in MatchData builds and runs, and its super
# answers MatchData's methods; a nil match answers as nil does.
class MatchData
  def respond_to?(n, all = false) = n == :zz || super
end

m = "a".match(/a/)
p m.respond_to?(:zz), m.respond_to?(:captures), m.respond_to?(:pre_match), m.respond_to?(:nope)
n = "a".match(/z/)
p n.respond_to?(:zz), n.respond_to?(:to_a)
[m, "s", 1, nil].each { |v| p v.respond_to?(:zz), v.respond_to?(:captures) }
