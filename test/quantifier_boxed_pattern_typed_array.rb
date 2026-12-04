# all?, any?, none? and one? on a typed Array with a boxed pattern (a
# value of more than one kind, or a splat's element) ask `pattern ===
# element`: a Class by kind, a Range by cover, a Regexp by match. count
# still asks ==.

pats = [Integer, 1..3, "a", /b/, Float]
cls = pats[0]
rng = pats[1]
str = pats[2]
re = pats[3]
fl = pats[4]
ints = [1, 2]
p ints.all?(cls), ints.any?(rng), ints.none?(rng), ints.one?(rng)
p ints.all?(str), ints.count(cls), ints.count(rng)
p %w[ab cb].all?(re), %w[ab cd].one?(re), %w[a b].any?(str)
p [1.5, 2.5].all?(fl), [1.5, 2.5].all?(cls)

def all_of(t, *a, &b) = t.all?(*a, &b)
p all_of([1, 2], Integer)
p all_of([1, 2], 1..1)
p(all_of([1, 2]) { |x| x > 0 })
p all_of(1..4, Integer)
