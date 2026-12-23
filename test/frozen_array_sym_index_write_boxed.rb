f = [1, 2, 3].freeze
begin
  f[:foo] = 1
rescue => e
  p e.class
end
begin
  f["x"] = 1
rescue => e
  p e.class
end
g = [1, 2]
begin
  g[:foo] = 1
rescue => e
  p e.class
end
s = +"abc"
s.freeze
begin
  s[:a] = "x"
rescue => e
  p e.class
end
f = nil if ARGV.size > 99
g = nil if ARGV.size > 99
s = nil if ARGV.size > 99
