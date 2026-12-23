# Struct.new with a leading nil defines an anonymous Struct.

def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

c0 = Struct.new(nil)
p [c0.name, c0.members, c0.new.to_a]

c1 = Struct.new(nil, :a, :b)
p [c1.name, c1.members, c1.new(1, 2).to_a]

c2 = Struct.new(nil, "x", "y")
p [c2.name, c2.members, c2.new(3, 4).to_a]

c3 = Struct.new(nil, :k, keyword_init: true)
p [c3.name, c3.members, c3.new(k: 9).to_a]

c4 = Struct.new(nil, :v) { def dbl = v * 2 }
p [c4.name, c4.members, c4.new(5).dbl]

c5 = Struct.new(nil, keyword_init: true)
p [c5.name, c5.members, c5.new.to_a]

t { Struct.new(nil, nil) }
t { Struct.new(123) }
t { Data.define(nil) }
