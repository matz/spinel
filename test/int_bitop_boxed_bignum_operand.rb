# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# An Integer's &, | and ^ with a right operand that may be a Bignum (read
# out of an Array that also holds Integers) answer the Bignum result.
[2**70 + 5, 3].each do |a|
  p [-1 ^ a, 1 ^ a, 6 & a, 4 | a]
end
x = [5, 2**80][1]
p 7 & x, 7 | x, 7 ^ x
y = [2**65, nil, 9][2]
p 12 & y
b = 2**70
p 3 | b, 3 & b
