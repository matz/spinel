# Regexp.union joins a Regexp by its to_s form with each `/` as the source has
# it. to_s and inspect write `\/`, for a literal to hold.
r = Regexp.new("a/b")
p(Regexp.union(r, /c/).source, Regexp.union(/c/, r).source)
p(Regexp.union(r, /c/), Regexp.union(r, /c/).to_s, r.to_s, r.inspect)

# a literal's `\/` is a `/` of its source; one Regexp.new was given stays, as
# does a `/` after an escaped backslash
p(Regexp.union(/a\/b/, /c/).source, Regexp.union(Regexp.new("a\\/b"), /c/).source)
p(Regexp.union(Regexp.new("\\\\/"), /c/).source, Regexp.union(Regexp.new("[/]/", Regexp::IGNORECASE), "x/y").source)
p(Regexp.union(Regexp.new("(?i)a/b"), /c/).source, Regexp.union(Regexp.new("\x01/"), /c/).source)

# the operands as a variable's Array, a splat and boxed values
list = [r, /c/]
mixed = [r, "x/y"]
p(Regexp.union(list).source, Regexp.union(*list).source, Regexp.union(mixed).source, Regexp.union(*mixed).source)
v = [r, 1].first
p(Regexp.union(v, /c/).source, Regexp.union("d", v).source)

# a lone Regexp is the answer itself
p(Regexp.union(r).source, Regexp.union([r]).source)
p(Regexp.union(r, /c/) == Regexp.new("(?-mix:a/b)|(?-mix:c)"), Regexp.union(r, /c/).match?("a/b"))
p("#{r}", /x#{r}/.source)
