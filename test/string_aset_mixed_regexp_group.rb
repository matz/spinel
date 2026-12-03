# s[re, n] = v with the Regexp held in a value of more than one type:
# the key's class picks the form when the call runs.
t = +"a bbb c"
t[[/a (bbb) c/, 1][0], 1] = "d"
p t

t = +"a bbb c"
t[[/(b+)/, 1][0], 0] = "XY"
p t

re = /(b)(b)/
re = nil if ARGV.size > 99
t = +"a bbb c"
t[re, 2] = "Z"
p t

# a start and a length read out of the same kind of value
t = +"hello"
t[[1, /x/][0], 2] = "EE"
p t
t[[0, "s"][0], [3, nil][0]] = "w"
p t

# the receiver mixed as well
u = [+"a bbb c", 1][0]
u[[/a (bbb) c/, 1][0], 1] = "d"
p u

u = [+"a bbb c", 1][0]
u[/(b)b(b)/, 2] = "Q"
p u

# a mixed receiver that is an Array takes a start and a length
w = [[1, 2, 3, 4], "s"][0]
w[[1, /x/][0], 2] = [9]
p w

# the value of the assignment
v = (t[[/l/, 1][0], 0] = "L")
p v, t

begin
  t = +"a bbb c"
  t[[/a (bbb) c/, 1][0], -2] = "d"
rescue => e
  p [e.class, e.message]
end
begin
  t = +"a bbb c"
  t[[/zzz/, 1][0], 0] = "d"
rescue => e
  p [e.class, e.message]
end
begin
  t = +"hello"
  t[[1, /x/][0], -1] = "d"
rescue => e
  p [e.class, e.message]
end
begin
  t = +"hello"
  t[[nil, /x/][0], 1] = "d"
rescue => e
  p [e.class, e.message]
end
begin
  "abc"[[/b/, 1][0], 0] = "d"
rescue => e
  p e.class
end
