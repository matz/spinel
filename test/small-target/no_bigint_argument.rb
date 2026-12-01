# --no-bigint: a value that can only be a Bignum is refused where it is
# handed straight to a method, as p and puts take it, with no slot to hold it.
x = 3
puts 2**70
p x
