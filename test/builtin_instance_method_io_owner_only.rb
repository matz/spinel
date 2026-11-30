# A capture that is only asked its metadata still compiles a wrapper whose
# body call must typecheck: `IO.instance_method(:is_a?)` had no call sites
# to size its forwarding from and, with the builtin's own accepted-count
# row unconsulted, forwarded zero arguments, so the body's `is_a?()` was an
# unsupported call and the capture refused to compile.
u = IO.instance_method(:is_a?)
p u.owner
p u.name
p u.arity
p u.class
