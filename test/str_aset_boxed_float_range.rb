# String#[]= with a Float-ended Range held in an untyped value truncates
# the ends, as with a typed Range.
r = [1.5..2].first
t = +"abcd"
t[r] = "Y"
p t
r2 = [0.9...2.7].first
u = +"hello"
u[r2] = "J"
p u
p "abcd"[r]
