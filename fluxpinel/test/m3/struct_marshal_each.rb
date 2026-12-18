# Struct#each and #each_pair without a block answer an Enumerator, and
# Marshal writes and reads a Struct and a Data as CRuby does (`S`).
S = Struct.new(:a, :b)
s = S.new(1, 2)
e = s.each
p e.class, e.to_a, e.size
p s.each_pair.to_a
p s.each_pair.class
p s.each.with_index.to_a
p s.each_slice(1).to_a
p s.each { |v| v }.equal?(s)

dumped = Marshal.dump(s)
p dumped
back = Marshal.load(dumped)
p back, back == s, back.class
p back.a, back.b

D = Data.define(:q, :r)
d = D.new(q: 3, r: "x")
p Marshal.dump(d)
back = Marshal.load(Marshal.dump(d))
p back, back == d, back.frozen?

K = Struct.new(:a, keyword_init: true)
p Marshal.load(Marshal.dump(K.new(a: 1)))

nest = [S.new(1, [S.new(3, 4)]), d, { k: S.new("a", nil) }]
p Marshal.load(Marshal.dump(nest)) == nest
shared = S.new(5, 6)
two = Marshal.load(Marshal.dump([shared, shared]))
p two[0].equal?(two[1])
loop_s = S.new(1, nil)
loop_s.b = loop_s
l = Marshal.load(Marshal.dump(loop_s))
p l.b.equal?(l)
p Marshal.load(Marshal.dump(S.new(1.5, :sym)))

begin
  Marshal.dump(Struct.new(:z).new(1))
rescue TypeError => ex
  p ex.class
end
begin
  Marshal.load("\x04\bS:\x06S\a:\x06xi\x06:\x06bi\a")
rescue TypeError => ex
  p ex.message
end
begin
  Marshal.load("\x04\bS:\x06S\x06:\x06ai\x06")
rescue TypeError => ex
  p ex.message
end
begin
  Marshal.load("\x04\bS:\x08Nopei\x00")
rescue ArgumentError => ex
  p ex.class
end

# the Enumerator reads the members when it runs
x = S.new(1, 2)
e = x.each
x.a = 9
p e.to_a, e.size
pe = x.each_pair
x.b = 8
p pe.to_a
p x.each.next
