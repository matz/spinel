# An inherited iteration takes its block through the boxed Range view.
class Interval < Range
end

interval = Interval.new(2, 4)
p interval.map { |i| i * 2 }
p interval.collect(&:to_s)
p interval.sum { |i| i + 1 }
