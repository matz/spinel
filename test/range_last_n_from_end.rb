# spinel: int64
# Range#last(n) on an Integer Range takes its last n members from the end,
# for a Range to the word's end and a beginless one too, and a count past
# the largest Array is ArgumentError.
def pass(x) = x
def t
  p yield
rescue ArgumentError, RangeError, TypeError => e
  p e
end
t { pass(..5).last(pass(9223372036854775807)) }
t { pass(...5).last(pass(9223372036854775807)) }
t { pass(..5).last(pass(3)) }
t { pass(0..9223372036854775807).last(pass(3)) }
t { pass(0..9223372036854775807).last(pass(9223372036854775807)) }
t { pass(9223372036854775805..9223372036854775807).last(pass(9223372036854775807)) }
t { pass(-9223372036854775808..9223372036854775807).last(pass(2)) }
t { pass(-9223372036854775808...-9223372036854775807).last(pass(3)) }
t { pass(3..1).last(pass(-1)) }
t { pass(1..).last(pass(-1)) }
t { pass(1..3).last(pass(1152921504606846976)) }
r = 0..9223372036854775807
t { r.last(3) }
t { r.last(9223372036854775807) }
q = 9223372036854775805..9223372036854775807
t { q.last(2147483648) }
t { (1..3).last(0) }
t { (..5).last(2) }
t { (3..1).last(-1) }
t { (1..).last(-1) }
