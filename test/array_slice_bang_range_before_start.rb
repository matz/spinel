# Array#slice! with a Range whose begin lies before the first element
# answers nil and leaves the Array alone, on Integer, Float, String and
# boxed Arrays.
a = [1, 2, 3, 4, 5]
p a.slice!(-6..4)
p a
p a.slice!(-9..1)
p a
p a.slice!(-5..1)
p a
f = [1.5, 2.5, 3.5]
p f.slice!(-4..2), f
s = %w[a b c]
p s.slice!(-4...2), s
m = [1, "x", :y]
p m.slice!(-4..0), m
p m.slice!(-3..0), m
