class Tr < Time; def -(o) = :tr_minus; end
class Rg < Range; def ==(o) = :rg_eq; end
a = [Tr.at(5), Time.at(5), 3]
p a.map { |x| x.is_a?(Time) ? (x - 1).class : 0 }
b = [Rg.new(1, 2), (1..2), 3]
p b.map { |x| x.is_a?(Range) ? (x == (1..2)) : 0 }
p b.map { |x| x.is_a?(Range) ? (x != (1..2)) : 0 }
class Time; def -(o) = :time_minus; end
class Range; def ==(o) = :range_eq; end
