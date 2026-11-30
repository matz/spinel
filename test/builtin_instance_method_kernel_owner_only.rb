# Kernel.instance_method's wrapper forwards `*args` plus its own `&__bam_b`
# block. The block-carrying clone of the body call kept its splat whole,
# so `is_a?(*a, &b)` splatted the rest array into `is_a?`'s class-argument
# slot (an sp_PolyArray where an sp_RbVal was read) and the generated C did
# not compile.
u = Kernel.instance_method(:is_a?)
p u.owner
p u.name
p u.arity
