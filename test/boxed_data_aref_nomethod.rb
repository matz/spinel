# A boxed Data has members but no []: every index form raises NoMethodError,
# where the read answered the member. A Struct still reads its members, and
# a Data still answers to_h, its readers and pattern matching.
D = Data.define(:a, :b)
S = Struct.new(:a, :b)
d = [D.new(a: 1, b: 2), 3][0]
k = [:a, 0][0]
p((d[0] rescue $!.class))
p((d[:a] rescue $!.class))
p((d["b"] rescue $!.class))
p((d[k] rescue $!.class))
p((d[0, 1] rescue $!.class))
begin
  d[:a]
rescue NoMethodError => e
  puts e.message
end
p d.to_h
p d.a
case d
in {a: Integer => x} then p x
end
s = [S.new(1, 2), 3][0]
p [s[0], s[:b], s["a"], s[k]]
p((d.dig(:a) rescue $!.class))
