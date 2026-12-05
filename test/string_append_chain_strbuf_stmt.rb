# A chain of String appends at statement level whose base is a shared
# buffer (a local promoted by its appends) appends in place, one link at a
# time in order, however long: a link that reads the base appends the text
# the links before it left, an alias of the base sees every link, and the
# chain in value position answers the base itself.
s = +"a"
s << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x" << "x"
s << s << s
puts s.size
t = +"b"
t << "1" << "#{t.size}" << t << "!" << t
puts t
h = { k: s }
s << "Z" << "Z"
puts h[:k].size
u = +"c"
v = (u << "d" << "e" << u)
puts v, v.equal?(u)
w = +""
70.times { w << "q" }
w << w << "end" << w.size.to_s
puts w.size
puts w[-6..]

# each link runs in its place: the statements a link puts ahead of itself
# (a block's `xs.map { ... }.join`) run after the links before it, not
# ahead of the chain
xs = [1, 2]
o = +"o"
o << (puts "first"; "b") << xs.map { |x| puts "second"; x }.join
p o
def tick(v) = (puts "tick #{v}"; v.to_s)
q = +""
q << tick(1) << xs.map { |x| puts "map"; x * 2 }.join(",") << tick(2) << "#{tick(3)}!"
p q
r = +"r"
r << (puts "x"; "1") << xs.select { |x| puts "sel"; x > 1 }.join << (puts "y"; "2")
p r

# a method ending in a long chain whose first link rebinds the base answers
# the String the chain appended to, the one the receiver read first, not the
# one the link bound (the base is held ahead, desugar_mutator_recv_rebind)
def rebound_tail
  s = +"a"
  s << (s = +"b"; "x") << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y" << "y"
end
rt = rebound_tail
p [rt.size, rt[0, 4]]
