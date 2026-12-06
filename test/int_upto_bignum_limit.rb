# spinel: int64
# An Integer counter's upto or downto with a Bignum limit: one behind the
# counter walks nothing, one ahead of it walks until the block breaks.
def pass(x) = x

x = []; 9223372036854775806.downto(9223372036854775808) { |i| x << i }; p x
x = []; -9223372036854775807.upto(-9223372036854775809) { |i| x << i }; p x
x = []; -9223372036854775808.upto(-9223372036854775809) { |i| x << i }; p x
x = []; 9223372036854775807.downto(18446744073709551616) { |i| x << i }; p x
x = []; 5.upto(pass(9223372036854775808)) { |i| x << i; break if i > 7 }; p x
limit = -9223372036854775809
x = []; -5.downto(limit) { |i| x << i; break if i < -7 }; p x
x = []; pass(3).upto(-18446744073709551616) { |i| x << i }; p x
