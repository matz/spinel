s = [+"hello", 1][0]
s.bytesplice(1..1, "E") << "?"
p s
t = [+"hello", 1][0]
t.bytesplice(1, 1, "E") << "?"
p t
u = +"hello"
u.bytesplice(1, 1, "E") << "?"
p u
