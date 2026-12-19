# spinel: reject-unsupported: unsupported multiple assignment to `$$`
# A read-only global as a multiple assignment's target: CRuby raises NameError there.
$$, x = 1, 2
p x
