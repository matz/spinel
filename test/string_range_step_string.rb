# A String Range stepped by a String: the step is added to the begin by
# `+` while the member stays within the end (CRuby 4.0's non-Integer step).
r = []
("A".."AAA").step("A") { |x| r << x }
p r
r = []
("A"..."AAA").step("A") { |x| r << x }
p r
r = []
("a"..).step("b") { |x| break if x.size > 4; r << x }
p r
p(("b".."a").step("a").to_a)
e = ("a".."z").step("a")
p e.class
p e.size
p e.take(4)
p(("x"..).step("y").first(3))
