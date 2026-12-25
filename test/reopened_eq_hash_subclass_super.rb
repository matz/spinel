# spinel: gc-stress
# super in the == of a Hash subclass.
class Integer; def ==(o) = o.to_s == to_s; end
class HS < Hash; def ==(o) = super; end
a = HS.new; a[1] = 2; b = HS.new; b[1] = 2
p [a, a].count(b), [a, a].include?(b), [a, a].index(b), a == b, a != b, [a] == [b]
