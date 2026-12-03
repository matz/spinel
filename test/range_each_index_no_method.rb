# Range has no each_index (Array's): blockless, with a block or chained on,
# it is CRuby's NoMethodError, raised where the call runs.
def try
  yield
rescue NoMethodError => e
  p e.message
end
try { p (1..3).each_index }
try { (1..3).each_index { |i| p i } }
r = (1...4)
try { p r.each_index.to_a }
try { p (1..3).each_index.map { |i| i * 2 } }
try { p (1..3).each.each_index }
p [4, 5].each_index.to_a
p [4, 5].each.with_index.to_a
