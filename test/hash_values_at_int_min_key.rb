# spinel: int64
# Arithmetic on a large Integer can leave a fitting key in a Bignum slot.
big = 2**65
min = big - big - 9223372036854775807 - 1
words = {-9223372036854775808 => "min", 1 => "one"}
p words.values_at(min, big)
p words.fetch_values(min, 1)
nums = {-9223372036854775808 => 8, 1 => 2}
p nums.values_at(min, big)
p nums.fetch_values(min, big) { |k| k }
