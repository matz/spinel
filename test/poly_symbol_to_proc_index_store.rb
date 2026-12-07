# `to_proc` on a Symbol stored into a Hash by `h[k] = :name`, the one place
# the program makes a Symbol a Hash value, makes the Symbol's proc.
h = {}
h[:k] = :upcase
h[:n] = 2 if ARGV.size > 5
p h[:k].to_proc.call("x")
p [+"a", +"b"].map(&h[:k].to_proc)
p h[:k].to_proc.lambda?
