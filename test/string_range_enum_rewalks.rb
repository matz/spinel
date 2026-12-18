# A blockless String#upto or String Range#each laid its members out when
# the Enumerator was made, so a walk after the receiver changed counted
# from the old String. CRuby's Enumerator calls #each again at each walk.
s = +"a"
e = s.upto("c")
p e.to_a
s << "a"
p e.to_a, e.map(&:upcase)
t = +"08"
f = (t.."11").each
p f.next
t.replace("10")
f.rewind
p f.next, f.to_a, f.with_index.to_a

# A named walk run past its end by #next answers what its walk would with
# each block value nil, and a started walk cannot be copied (it would share
# the walk's place).
r = "a".."c"
[r.map, r.each].each do |g|
  3.times { g.next }
  begin
    g.next
  rescue StopIteration => x
    p x.result
  end
end
g = r.each
g.next
[:dup, :clone].each do |m|
  begin
    g.public_send(m)
  rescue TypeError => x
    p x.message
  end
end
g.rewind
p g.dup.next, g.next
# (one whose walk has ended copies as a fresh walk)
loop { g.next }
p g.dup.next
n = Enumerator.new { |y| y << 1; y << 2 }
n.next
begin
  n.dup
rescue TypeError => x
  p x.message
end
p r.each.with_index, r.each.each_slice(2)
