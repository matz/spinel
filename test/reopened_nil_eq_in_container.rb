# spinel: gc-stress
# A container compares a nil element by the == a program gives NilClass.
class NilClass; def ==(o) = o.equal?(:none); end

S = Struct.new(:m)
D = Data.define(:m)
T = Struct.new(:x, :y)
[:none, nil, false, 0].each do |b|
  p [S.new(nil) == S.new(b), S.new(b) == S.new(nil), D.new(m: nil) == D.new(m: b)]
  p [[nil] == [b], [b] == [nil], { k: nil } == { k: b }, { k: b } == { k: nil }]
  p [[9, nil].include?(b), [9, nil].index(b), [nil, 9].count(b), [nil, 9].rindex(b)]
  x = [9, nil, 8]
  p [x.delete(b), x, { k: nil }.value?(b), { k: nil }.key(b), { k: b }.rassoc(nil)]
end
p T.new(nil, 1) == T.new(nil, 1), T.new(nil, 1) == T.new(2, 1)
a = [1, 2]
a[3] = 4
p a.include?(nil), a.index(nil), a.count(nil), a.include?(:none), a == [1, 2, nil, 4]
