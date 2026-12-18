# A proc called for a boxed String bang's argument rebinds the receiver's
# local: the bang changes the String it read and the local keeps the rebinding.
w = +"ij"
n = proc { w = +"TU"; w = :s if ARGV.size > 99; "j" }
w.sub!(n.call, "K")
p w
v = +"ab"
m = -> { v = +"XY"; v = 1 if ARGV.size > 99; "b" }
p v.gsub!(m.call, "Z"), v
u = +"  q  "
k = proc { u = :t if ARGV.size > 99; nil }
u.strip!(*k.call)
p u
