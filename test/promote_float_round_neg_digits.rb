# spinel: int64
# --int-overflow=promote: a typed Float rounded at a literal negative digit
# count answers the Bignum when the multiple of ten passes the word, as the
# no-digits form does, where it raised RangeError.
f = 0.1
p f.ceil(-20)
p f.floor(-20)
p (-f).floor(-20)
p f.round(-20)
p 6.0e19.round(-20)
p 6.0e19.truncate(-19)
p (2.0**70).floor(-1)
p 5.0e19.round(-20, half: :even)
p 5.0e19.round(-20, half: :up)
m = :down
p 1.5e20.round(-20, half: m)
p 12345.0.ceil(-2)
p (12345.0.floor(-2) + 1).class
