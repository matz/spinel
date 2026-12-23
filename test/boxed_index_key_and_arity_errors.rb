# spinel: int64
# A boxed Integer read by a key that is no Integer, and a boxed Hash, Struct
# or Thread read by two arguments, raise as CRuby does, where the reads
# answered nil or a bit of the receiver.
class Idx; def to_int = 1; end
[7, 2**70 + 1].each do |n|
  v = [n, "s"][0]
  ["k", :k, nil, true, [1], {}, 3r, Idx.new, Object.new, 1.5].each do |k|
    p((v[k] rescue "#{$!.class}: #{$!.message}"))
  end
end
v = [7, "s"][0]
p((v["k"] rescue "#{$!.class}: #{$!.message}"))
p((v[:k] rescue "#{$!.class}: #{$!.message}"))
S = Struct.new(:a, :b)
K = Struct.new(:x, :y, keyword_init: true)
t = Thread.new { Thread.current[:x] = 1 }
t.join
[S.new(1, 2), K.new(x: 1, y: 2), t, {0 => :z}, Process.times].each do |r|
  w = [r, 3][0]
  p((w[1, 2] rescue "#{$!.class}: #{$!.message}"))
end
w = [t, 3][0]
p((w[0] rescue "#{$!.class}: #{$!.message}"))
p((w[-1] rescue "#{$!.class}: #{$!.message}"))
p w[:x]
p w["x"]
s = [S.new(1, 2), 3][0]
p [s[0], s[-1], s[:a], s["b"]]
