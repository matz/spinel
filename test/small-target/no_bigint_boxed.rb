# --no-bigint with boxed values: the runtime's boxed paths name the bigint
# functions on their Bignum branches, and the link takes the raising
# entries of lib/sp_bigint_none.c for them, not the bigint runtime.
x = [1.5, 2.5][0]
p x
y = [3, "s"][0]
p y
p x.to_r
# (a bit field read by a Range known only at run time: the boxed index read,
# whose Bignum branch names sp_bigint_low_u64 too)
r = [1..3, 2][0]
p 14[r]
