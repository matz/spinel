# spinel: int64
# An Integer's step with a block by a step typed Bignum walks as CRuby
# does: the counter takes the values the step lands on within the limit
# (-2**63 by 2**63 reaches 0), where converting the step to the counter's
# word raised RangeError before the first value.
def walk(from, to, by)
  x = []
  from.step(to, by) { |i| x << i; break if x.size > 3 }
  x
end

p((x = []; 0.step(9223372036854775807, 9223372036854775808) { |i| x << i; break if x.size > 3 }; x))
p((x = []; -9223372036854775808.step(9223372036854775807, 9223372036854775808) { |i| x << i; break if x.size > 3 }; x))
p((x = []; -1.step(-9223372036854775808, 9223372036854775808) { |i| x << i }; x))
p((x = []; 0.step(-9223372036854775808, -9223372036854775809) { |i| x << i }; x))
p((x = []; 5.step(9223372036854775807, 36893488147419103232) { |i| x << i }; x))
p((x = []; 9223372036854775807.step(-9223372036854775808, -18446744073709551615) { |i| x << i }; x))
n = 0
3.step(10, 18446744073709551616) { n += 1 }
p n
p walk(1, 9, 2)
p walk(1, 9, 9223372036854775808)
