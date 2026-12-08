# Proc#parameters(lambda: v) with a literal other than true, false or nil: truthy
p proc { |x| }.parameters(lambda: true)
p proc { |x| }.parameters(lambda: 123)
p proc { |x| }.parameters(lambda: nil)
p -> x { }.parameters(lambda: 123)
p -> x { }.parameters(lambda: false)
