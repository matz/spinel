S = Struct.new(nil, :foo)
p S.new(1).foo
p S.members
p S.name
T = Struct.new(nil, :a, :b, keyword_init: true)
p T.new(a: 1, b: 2).to_a
p Struct.new(nil, :x).new(5).x
