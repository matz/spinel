# spinel: int64
# A boxed Integer rounded to a negative digit count answers exactly, as the
# typed one does: the multiple may pass the word and be a Bignum, and a
# value past 2**53 keeps its low digits.
def id(x) = x
vals = [id(-1), id(4611686018427387903), id(-9223372036854775808),
        id(9223372036854775807), id(-25), id(15), id(7), "s"]
vals.each do |v|
  next if v.is_a?(String)
  p [v.floor(-1), v.ceil(-1), v.round(-1), v.truncate(-1)]
  p [v.floor(-19), v.ceil(-19), v.round(-19), v.truncate(-19)]
  p [v.floor(-20), v.ceil(-20), v.round(-20), v.truncate(-20)]
end
