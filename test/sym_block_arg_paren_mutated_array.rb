# A Symbol a store through parentheses puts into an Array
# (`(nil; b).fill { :pred }`) is one of the Symbols `&b[0]` may be.
b = [:succ, :succ]
(nil; b).fill { :pred }
p b
p [1, 2].map(&b[0])
c = [:succ]
(c) << :pred
p [1, 2].map(&c[1])
d = [:succ]
((nil; d))[0] = :pred
p [1, 2].map(&d[0])
