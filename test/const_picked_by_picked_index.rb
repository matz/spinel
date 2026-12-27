# A constant written with a part of a literal picked by an index or key
# that is itself picked out of a literal (`[a, b][[0, nil][0]]`) holds that
# part, as with a literal index: a class made so is the class a reopening
# of the constant adds to.
Anon = [Class.new, 1][[0, nil][0]]
class Anon; def hi = 2; end
p [Anon, nil][0].new.hi
p Anon.new.hi

H = { a: Class.new, b: 1 }[[:a, 1][0]]
class H; def hi = 3; end
p H.new.hi

B = [1, Class.new].fetch([1, 2].first)
class B; def hi = 4; end
p B.new.hi

C = [Class.new, 2][[0, puts("ran")][0]]
p C.class
