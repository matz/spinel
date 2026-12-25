s = "hello world"
u = s.dup
p u.slice!(/(or)(l)?/, -1), u
h = {r: /(or)(l)?/}
u = s.dup
p u.slice!(h[:r], -1), u
v = s.dup
v.slice!(h[:r], -1)
p v
