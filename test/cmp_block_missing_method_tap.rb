# A comparator or key block whose tail is a missing method's call read
# through `.tap { }` or `.itself` raises that call's NoMethodError.
def try
  p yield
rescue NoMethodError => e
  p [e.name, e.message]
end
try { [3, 1].sort { |a, b| a.nope(b).tap { } } }
try { [3, 1].sort { |a, b| a.nope(b).itself } }
try { [3, 1].max { |a, b| a.nope(b).tap { } } }
try { [3, 1].min { |a, b| a.nope(b).tap { } } }
try { [3, 1].minmax { |a, b| a.nope(b).tap { } } }
try { [3, 1].sort_by { |a| a.nope.tap { } } }
try { [3, 1].min_by { |a| a.nope.tap { } } }
try { %w[b a].sort { |a, b| a.nope(b).tap { } } }
try { [3, 1].sort { |a, b| (a <=> b).tap { } } }
