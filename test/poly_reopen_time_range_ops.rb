# Reopened operators of Time and Range, reached through a boxed receiver.

class Range
  def ==(o) = :req
  def eql?(o) = :reql
  def +(o) = :rplus
end

class Time
  def +(o) = :tplus
  def -(o) = :tminus
  def <(o) = :tlt
  def %(o) = :tmod
end

a = [1..2, Time.at(0), 3]
r = a[0]
t = a[1]
p r == (1..2), t + 1, t - 1, t < t, t % 2, r + 1
p r != (1..2)
p r.eql?(1..2)
p a[0] == a[0]
p (1..2) == (1..2), Time.at(0) + 1, Time.at(0) - 1

class Integer; def +(o) = 42; end
class Float; def -(o) = 43; end
class MatchData; def ==(o) = :mdeq; end
class Range; def hash = 1; end
class Time; def ==(o) = true; end
b = [1..2, Time.at(0), 3, 2.5, "x".match(/x/)]
p b[2] + 1, b[3] - 1, b[4] == 1
p [1..2] == [3..4]
p [Time.at(0)] == [Time.at(5)]
p b.include?(Time.at(9))
p b.index(1..9)
p b.first(2).count(5..6)
p({ (1..2) => 1 }[1..2])
