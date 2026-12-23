# A Range's blockless each_with_object(memo) is an Enumerator whose each
# with a block runs each_with_object and answers the memo, chained
# straight onto the Range or through a local.
p (1..3).each_with_object([]).each { |i, acc| acc << i * i }
p((1..3).each_with_object("").each { |i, acc| })
p((1..3).each_with_object({}).each { |i, acc| acc[i] = i * 2 })
p((1..3).each_with_object(0).each { |i, acc| })
p((1...1).each_with_object([]).each { |i, acc| acc << i })
r = 1..4
p r.each_with_object([]).each { |i, acc| acc << i if i.even? }
e = (1..3).each_with_object([])
p e.each { |i, acc| acc << i }
p e.size
p((1..3).each_with_object([]).to_a)
p((1..3).each_with_object([]).map { |i, acc| i })
p((1..3).each_with_object([]).class)
p((1..3).each_with_object([]).next)
