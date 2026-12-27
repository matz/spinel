# inject and reduce by << and % over Strings, by a Symbol argument or a block argument, and over no elements.
def words = ["a".dup, "b".dup, "c"]
p words.inject(:<<), words.reduce(:<<), words.inject("z".dup, :<<)
w = words
p w.inject(:<<), w
p ["%s-%s".sub("-%s", "!"), "x"].inject(:%)
p ["%s", "x"].reduce(:%), ["%05d", "42"].inject(:%)
p words.inject(&:<<), words.inject("y".dup, &:<<)
p ["q"].inject(:<<), words.first(0).inject(:<<)
s = "".dup
p %w[a b c].inject(s, :<<), s
p words.map(&:dup).inject(:<<).size
p words.inject(:+), words.inject("k", :+)
p({ a: "x".dup, b: "y" }.values.inject(:<<))
v = [words, 1]
p v[0].inject(:<<)
op = :<<
p words.inject(op), words.first(0).reduce(:<<), [].inject(:<<), [].inject(:%)
r = [1, 2, 3]
p r.inject(:<<), r.inject(:%), r.inject([], :<<), (1..3).inject(:<<)
mix = [[1], 2, 3]
p mix.inject(:<<)
