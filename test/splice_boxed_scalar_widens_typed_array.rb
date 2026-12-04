# A splice `a[start, len] = v` of a value of more than one type into an
# Array of one kind: a Symbol, a Float or a String that value may be is
# one element of its own, as CRuby stores it, not a TypeError; an Array it
# may be splices its elements in.
vals = [:x, 1.5, "s", [7, 8]]
4.times do |i|
  a = [1, 2, 3]
  v = vals[i]
  a[0, 1] = v
  p a
end

b = [1.5, 2.5]
w = [3, "t"][1]
b[1, 1] = w
p b

c = ["p", "q"]
u = [:sym, "r"][0]
c[0, 2] = u
p c
