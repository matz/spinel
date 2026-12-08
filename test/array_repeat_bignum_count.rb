# spinel: int64
# Array#* and String#* with a count typed Bignum, or a boxed one, answer as
# with an Integer count in the word, and one past the word is the count's
# conversion RangeError, not a TypeError naming the receiver.
def pass(x) = x
def any(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

t { [1, 2] * pass(2) }
t { [1, 2] * pass(9223372036854775808) }
t { ["x"] * pass(9223372036854775808) }
t { "ab" * pass(9223372036854775808) }
t { [] * pass(9223372036854775808) }
t { [1, 2] * pass(-1) }

# a boxed receiver and a boxed count
t { any([1, 2]) * any(3) }
t { any([1, 2]) * any(9223372036854775808) }
t { any(["b", "a"]) * any(9223372036854775808) }
t { any([]) * any(-9223372036854775809) }
t { any("ab") * any(9223372036854775808) }
t { any(1.5) * any(2) }
