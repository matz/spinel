# values_at with no argument on a Struct held boxed (a local a write that
# never runs widens): [] as CRuby answers, through the poly arm that serves a
# Struct as it serves an Array or a Hash (the Array and Hash faces alone left
# the Struct to NoMethodError).
S = Struct.new(:a, :b)
s = S.new(1, 2)
s = "" if ARGV.size > 99
p s.values_at
p s.values_at(0)
p s.values_at(1, 0)
a = [7, 8]
a = nil if ARGV.size > 99
p a.values_at
h = { k: 1 }
h = 2 if ARGV.size > 99
p h.values_at
