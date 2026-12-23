# spinel: gc-stress
# The Random that shuffle's random: argument makes stays rooted while
# the shuffled copy is built, on a receiver held boxed.
s = %w[a b c d e f g h]
p ("x".dup; s).shuffle(random: Random.new(9)) == s.shuffle(random: Random.new(9))
t = ("x".dup; s.dup)
t.shuffle!(random: Random.new(3))
u = s.dup
u.shuffle!(random: Random.new(3))
p t == u
p s.shuffle(random: Random.new(5)).sort == s
