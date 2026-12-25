# A fold whose block answers true or false, where the seed is of another
# kind: the block's answer is not kept in the seed's slot.
p [2].inject(:s) { |a, b| a == b }
p [2].inject("s") { |a, b| a == b }
p [2].inject({}) { |a, b| a == b }
p [2].inject([]) { |a, b| a == b }
p [[1]].inject([1]) { |a, b| a == b }
p [1, 2].each_with_index.inject([1]) { |a, b| a == b }
p [2].inject(:s, :==), [2].inject("s", :==), [[1]].inject([1], :==)
p [2].inject(1.5, :<), [2].inject(3, :<=>), [2].inject(nil, :==)
p [2, 3].inject([]) { |a, b| a << b; a }
p [2, 3].inject({}) { |a, b| a[b] = 1; a }
# an empty Array answers a Symbol seed
p [].inject(:seed, :==), [].inject(:seed, &:==), [].inject(:seed) { |a, b| a }
p [].inject(:==), [].inject(:seed, :gcd)
