# The value of a global's op-assign with a Bignum operand is the Bignum
# it stores: typed Integer, the consumer took the pointer into an sp_int
# and the C did not build.
$s = 10
x = ($s -= 2**63)
p x
p $s
y = ($s += 2**64)
p y
$t = 1
p($t += 2)
