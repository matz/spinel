o = ARGV.empty? ? {} : [1, 2, 3]
o[0..1] = [8]
p o
h = ARGV.empty? ? {a: 1} : [1, 2, 3]
h[0..1] = [8]
p h
def poly(o, i) = o[i..i+1] = ["w"]
poly(%w[a b c d], 1)
hash = {}
poly(hash, 1)
p hash
