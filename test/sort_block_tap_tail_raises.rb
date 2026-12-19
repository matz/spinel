# A comparator block whose last call fails with NoMethodError raises it
# when the call is followed by `.tap { }`, as it does without. The tap's
# untyped value made sort stand down to the blockless natural order.

def try
  p yield
rescue NoMethodError => e
  p e.name
end

try { [3, 1].sort { |a, b| a.nope(b).tap { } } }
try { [3, 1].sort { |a, b| a.nope(b) } }
try { [3, 1].min { |a, b| a.nope(b).tap { } } }
try { [3, 1].max { |a, b| a.nope(b).tap { }.tap { } } }
try { [3, 1, 2].sort { |a, b| (b <=> a).tap { } } }
