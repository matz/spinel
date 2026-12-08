# spinel: int64
# last(n) on a boxed receiver with a count typed Bignum: an empty Integer
# Range answers [] and a Float Range cannot iterate before the count is
# converted, as CRuby does; any other receiver converts it first, where
# one past the word is "bignum too big to convert into 'long'".
def any(x) = x
def pass(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

pass(2)
t { any(1..0).last(pass(9223372036854775808)) }
t { any(1...1).last(pass(9223372036854775808)) }
t { any(1.0..2.0).last(pass(9223372036854775808)) }
t { any(1..3).last(pass(9223372036854775808)) }
t { any(1..).last(pass(9223372036854775808)) }
t { any([1, 2]).last(pass(9223372036854775808)) }
t { any([]).last(pass(9223372036854775808)) }
t { any(1..5).last(pass(2)) }
t { any([1, 2, 3]).last(pass(2)) }
