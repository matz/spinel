# spinel: reject-unsupported: unsupported call
# the block argument of `binding` runs, which the rewrite would drop
def g(&b) = b.binding(&(puts(:converted); nil)).eval("proc { |m| $~ = m }")
p g { $~ }.call("a".match(/a/))
