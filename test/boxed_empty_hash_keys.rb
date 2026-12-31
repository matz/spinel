a = Hash.new(-1)
a = a.min_by(0) { |k, v| v }.to_h
a["key"] = 8
a[:key] = 9
p a, a.default

n = [[1, 2], nil][1].to_h
n[3] = :three
p n
r = [[1, 2], (3...3)][1].to_h
r["x"] = 1
p r
s = [3, ("b".."a")][1].to_h
s[nil] = 2
p s

h = [[1, 2], []][1]
h = Hash[h]
h["h"] = 8
p h
m = [{}, 3][0]
m = Hash[m]
m[1] = 9
p m
x = [[], 3][0]
l = Hash[*x]
l[2.5] = :x
p l
