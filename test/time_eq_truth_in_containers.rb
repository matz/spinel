# Containers take the truth of what a program's Time#== gives.
class Time
  def ==(o) = o.is_a?(Time) ? (o.to_i > 0 ? 1 : nil) : nil
end
a, b = Time.at(0), Time.at(1)
p [a].include?(b), [b].include?(a), [a].index(b), [a, a].count(b)
