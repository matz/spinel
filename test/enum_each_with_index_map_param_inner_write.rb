# enum.each_with_index.map over an Enumerator whose block's inner block may
# write another kind into the index parameter: the parameter keeps the
# Integer the pair gives until the write runs.
p (1..2).each.each_with_index.map { |x, i| ARGV.each { i = 1.5 }; x * i }
p (1...4).each.each_with_index.map { |x, i| ARGV.each { i = Struct.new(:a).new(1) }; x * i }
p (1..3).each.each_with_index.map { |x, i| [1].each { i = 0.5 }; x * i }
p (1..2).each.each_with_index.map { |x, i| [x, i] }
