# `case x when nil` (or `when true`, `when false`) with x a Range, a Rational
# or a Complex held by value never matches; the C compared the struct with 0
# and did not build. A Symbol subject holds nil as (sp_sym)-1, so the first
# Symbol interned (id 0) no longer reads as nil.
s = :first
p(case s when nil then :nil else :other end)
r = (1..2)
p(case r when nil then :nil else :other end)
fr = (1.0..2.0)
p(case fr when nil then :nil else :other end)
sr = ("a".."b")
p(case sr when nil then :nil else :other end)
q = Rational(1, 2)
p(case q when nil then :nil when true then :true when false then :false else :other end)
z = Complex(1, 2)
p(case z when nil then :nil when true then :true when false then :false else :other end)
def f(x) = x > 0 ? :a : nil
p(case f(0) when nil then :nil else :other end)
