class Stamp < Time; end
a = Stamp.at(0).utc
d = a.dup
p a == d
p a.eql?(d)
p a == Time.at(0).utc
p Time.at(0).utc == a
p a == Stamp.at(0).utc
p a <=> d
p a < Stamp.at(60)
