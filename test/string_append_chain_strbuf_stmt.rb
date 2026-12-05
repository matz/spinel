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
