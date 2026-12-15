# String <=> holds receiver handle across RHS mutation that grows buffer
# and even when RHS rebinds the receiver local.
cmp_s = +"a"
p(cmp_s <=> (cmp_s << ("z" * 40); cmp_s))
cmp_s2 = +"a"
p(cmp_s2 <=> (cmp_s2 << ("z" * 40); cmp_s2 = +"a"; "az"))
cmp_nil = nil
p [cmp_nil <=> "a", "a" <=> cmp_nil, cmp_nil <=> cmp_nil]
