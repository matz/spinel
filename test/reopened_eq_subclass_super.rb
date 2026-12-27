# spinel: gc-stress
# super in the == of an Array or Hash subclass is the builtin's, with Integer's == reopened, once or twice.
class Integer; def ==(o) = o.to_s == to_s; end
class Sub < Array; def ==(o) = super; end
a = Sub.new([1, 2]); b = Sub.new([1, 2])
p [a, a].count(b)
p [a, a].include?(b), [a, a].index(b), [a, a].rindex(b), { 1 => a }.value?(b), { 1 => a }.key(b)
p [a, 3].count(b), [a, a].dup.delete(b) == b, [[a, 1]].assoc(b) == [a, 1]
p [a] == [b], a == [1, 2], [1, 2] == a, [a, 1][0] == b, [a, 1][0] != b
class Integer; def ==(o) = o.to_s.eql?(to_s); end
a = Sub.new([1, 2]); b = Sub.new([1, 2])
p [a, a].count(b)
p [a, a].include?(b), [a, a].index(b), [a, a].rindex(b), { 1 => a }.value?(b), { 1 => a }.key(b)
p [a, 3].count(b), [a, a].dup.delete(b) == b, [[a, 1]].assoc(b) == [a, 1]
p [a] == [b], a == [1, 2], [1, 2] == a, [a, 1][0] == b, [a, 1][0] != b
class Conv
  def to_ary = [1, 2]
  def ==(o) = :conv
end
a = Sub.new([1, 2])
x = [a, 3]
p x[0] == Conv.new, x[0] == 5, x[0] == nil, x[0] == [1, 2], x[0] == [1, 3], x[0] == a, x.count([1, 2]), x.count("3")
p [1, "1"].count("1"), [true, 2.0].index(2.0)
