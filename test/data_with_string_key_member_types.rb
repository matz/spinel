# Data#with on a receiver whose class the compiler knows gives a member the
# value under a String key, or under a key the run computes, as it gives one
# under a Symbol key: a nil where the member held Integers, a String where it
# held Integers.
# (each call at the top level: on a local the compiler types, not in a block)
A = Data.define(:x, :y)
a = A.new(x: 1, y: 2)
begin
  p a.with("x" => nil)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

B = Data.define(:x, :y)
b = B.new(x: 1, y: 2)
begin
  p b.with("x" => "s")
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
begin
  p b.with("y" => 7)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

C = Data.define(:x, :y)
c = C.new(x: 1, y: 2)
k = [:x, :y].first
begin
  p c.with(k => nil)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

D = Data.define(:x, :y)
d = D.new(x: 1, y: 2)
begin
  p d.with(k => "str", y: 3)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
