def cut(v) = v.chop!
t = +"abcd"
cut(t)
p t
n = 0
while t.size > 0 && n < 10
  cut(t)
  n += 1
end
p n, t
