# A != captured by an alias is the builtin one, which calls the reopened ==.
class Range
  alias ne_b !=
  def ==(o) = (puts "Range =="; true)
end
class Time
  alias ne_b !=
  def ==(o) = (puts "Time =="; true)
end
r = (1..2)
t = Time.at(1)
rs = [(3..4), 5]
ts = [Time.at(2), 5]
p r.ne_b(rs[0])
p r.ne_b(rs[1])
p r != rs[0]
p t.ne_b(ts[0])
p t.ne_b(ts[1])
p t != ts[0]
