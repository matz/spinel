# spinel: int64
# Range#last(n) of an Integer Range at either end of the word takes the
# elements it holds: a count past the range starts at its begin (end - n + 1
# wrapped below -2**63), and the walk stops at an end of 2**63 - 1.
def id(x) = x
def rid(x) = x
lo = rid(-9223372036854775808..-9223372036854775806)
p lo.last(id(3)), lo.last(id(2147483648)), lo.last(id(9223372036854775807))
hi = rid(9223372036854775805..9223372036854775807)
p hi.last(id(2)), hi.last(id(5)), hi.last(id(0))
p rid(9223372036854775805...9223372036854775807).last(id(9))
p rid(1...10).last(id(3)), rid(5..1).last(id(3)), rid(1..10).last(id(10))
