class Rev < Time
  def <=>(o) = o.to_i <=> to_i
end
a = Rev.at(0)
b = Rev.at(60)
p a < b, a > b, a == b, a <=> b
p [a, b].sort.map(&:to_i)
p [a, b].max.to_i, [a, b].min.to_i
p a.between?(b, b), a.clamp(b, b).to_i
p Time.at(0) < b, Time.at(0) <=> b
x = [a, 5].first
p x < b, x <=> b
t = ARGV.empty? ? b : nil
p Time.at(30) < t
p Time.at(30) <=> t
p Time.at(30) == t
p b == Time.at(60)
p Time.at(60) == b
p b.eql?(Time.at(60))
p [b, a].sort { |u, v| u <=> v }.map(&:to_i)
p [a, b].minmax.map(&:to_i)
p [a, b].sort_by(&:to_i).map(&:to_i)
