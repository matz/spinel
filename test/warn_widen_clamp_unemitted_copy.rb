# Float#clamp's error text reads Comparable's `__cmp_repr`: the copies the
# calls use are typed Float, and the two left over have no function and no
# call site, so --warn-widen names none of their slots (the Makefile's
# infer-test compiles this with --warn-widen).
#: (Float x) -> Float
def unit(x) = x.clamp(0.0, 1.0)
p unit(1.5), unit(-0.5), unit(0.25)
