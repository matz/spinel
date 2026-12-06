# spinel: int64
# Range#first(n) of an endless Range walks on past 2**63 - 1 into Bignums,
# as CRuby does; a range with an end stops inside the word.
def rid(x) = x
def n(x) = x
e = rid(9223372036854775806..)
p e.first(n(2))
p e.first(n(3))
p e.first(n(5))
p rid(1..).first(n(3))
p rid(9223372036854775805..9223372036854775807).first(n(4))
p rid(0..9223372036854775807).first(n(3))
p (9223372036854775806..).first(n(3))
p (1..5).first(n(3))
# a boxed Range walks as the typed one does
def box(x) = x
box("s")
p box(9223372036854775806..).first(n(3))
