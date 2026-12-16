# A Rational or Float index on a receiver of more than one type (here one
# that may be nil) is the Integer it truncates to: a MatchData answers that
# group, and an Array, a String and a Symbol that element.
md = /(f)(o)/.match("fo")
md = nil if ARGV.size > 99
p md[2r], md[1r], md[1.5], md[Rational(3, 2)], md[-1r]
a = [1, 2, 3]
a = nil if ARGV.size > 99
p a[1r], a[1.5], a[Rational(5, 2)], a[-1r]
s = "abc"
s = nil if ARGV.size > 99
p s[1r], s[1.5]
y = :xyz
y = nil if ARGV.size > 99
p y[2r]
