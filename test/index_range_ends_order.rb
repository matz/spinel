x = [1, 2, 3, 4]
n = 0
p x[(n += 1)..(n += 1)]
m = 2
p x[m..(m = 3)]
a = nil
p x[(a = 1)..a]
s = "abcdef"
q = 0
p s[(q += 1)..(q += 2)]
