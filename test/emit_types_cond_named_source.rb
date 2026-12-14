# Source names that begin with __cond: a parameter and globals of the
# program's own, beside a conditional def whose cell the compiler makes.
# --emit-types lists each of them (the Makefile's infer-test reads the
# JSON).
def probe(__condition) = __condition
$__cond_def1 = 5
p $__cond_def1
$__cond_default = 2
p $__cond_default
def go(a) = a
def go(a) = a + 1 if ARGV.size > 3
p go(1), probe(3)
