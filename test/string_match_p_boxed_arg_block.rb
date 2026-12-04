# match? takes no block: one given beside a boxed pattern is not run, as
# CRuby leaves it, where the call raised NoMethodError.

def k(t, *a, &b) = t.match?(*a, &b)
p k("abc", /b/) { 1 }
p k("abc", "b", 2) { 1 }
p k("abc", "c", 1)

pr = proc { raise "not run" }
x = [/b/, "c", "z"]
p "abc".match?(x[0]) { raise "not run" }
p "abc".match?(x[1], &pr)
p "abc".match?(x[2], 0) { raise "not run" }
p :abc.match?(x[1]) { raise "not run" }
