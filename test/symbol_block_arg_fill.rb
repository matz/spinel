# Array#fill stores its first argument (with a start and a length after
# it), or the block's answers: either reaches a Symbol passed as a block.
a = [:succ, :succ]
a.fill(:pred, 0, 1)
p [1, 2].map(&a[0])
p [1, 2].map(&a[1])
b = [:succ, :succ]
b.fill { :pred }
p [1, 2].map(&b[0])
