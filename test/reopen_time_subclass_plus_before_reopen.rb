class Tr < Time; def +(o) = :tr_plus; end
a = [Tr.at(0), Time.at(0), 3]
p a.map { |x| x.is_a?(Time) ? (x + 1).class : 0 }
class Time; def +(o) = :time_plus; end
