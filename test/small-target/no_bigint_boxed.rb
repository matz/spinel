# --no-bigint with boxed values: the runtime's boxed paths name the bigint
# functions on their Bignum branches, and the link takes the raising
# entries of lib/sp_bigint_none.c for them, not the bigint runtime.
x = [1.5, 2.5][0]
p x
y = [3, "s"][0]
p y
p x.to_r
