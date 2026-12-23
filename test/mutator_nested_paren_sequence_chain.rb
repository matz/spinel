# A chain of String mutators whose receivers are parenthesized sequences,
# each holding the previous call, builds at any depth and appends to the
# String the innermost one names; a sequence ending in a variable, a
# conditional or a write still reaches it through nested parens.
s = +"Ab"
u = (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; (nil; s).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")).concat("x")
p u.size, s.size, u.equal?(s)
s = +"Ab"
u = (nil; (nil; (nil; s).concat("x")).concat("y")).concat("z")
p u, s, u.equal?(s)
s = +"a"
t = +"b"
c = ARGV.empty?
u = (nil; (nil; (c ? s : t)).concat("x")) << "y"
p u, s, t
s = +"a"
((s)) << "x"
(((nil; s))) << "y"
p s
s = +"a"
t = +"b"
c = !ARGV.empty?
((nil; (c ? s : t))) << "q"
p s, t
s = +"a"
x = (nil; (nil; s << "1") << "2") << "3"
p x, s
@v = nil
((nil; (@v ||= +"k"))) << "w"
p @v
