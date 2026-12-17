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
