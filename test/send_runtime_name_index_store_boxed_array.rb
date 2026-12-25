def s(o, m, *a, &b) = o.__send__(m, *a, &b)
k = ARGV.size
x = [[1, 2, 3], +"abc"][k]
p s(x, :[]=, 1, "q")
p x
