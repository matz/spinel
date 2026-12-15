# A String read from a mixed array accepts character sets and ignores a
# literal block. Convert sets only on the String arm of the dispatch.
class StripSet
  def to_str = "x"
end

k = ARGV.size
s = ["xyxy", 1][k]
set = ["xy", 1][k]
p s.strip("x") { raise "unused" }
p s.lstrip(set, "x") { raise "unused" }
p s.rstrip("y", "xy") { raise "unused" }
p s.strip(StripSet.new)
p s.rstrip(set)
begin
  s.strip(1)
rescue TypeError => e
  puts e.message
end
begin
  s.lstrip("x", nil) { raise "unused" }
rescue TypeError => e
  puts e.message
end
begin
  s.rstrip([false, "x"][k])
rescue TypeError => e
  puts e.message
end

# A user method still receives the unconverted argument and the block.
class Other
  def strip(x)
    yield x
  end
end
v = ["xyx", Other.new, 1]
p v[k].strip("x") { "bad" }
p v[k + 1].strip(123) { |x| x + 1 }
begin
  v[k + 2].strip(nil)
rescue NoMethodError => e
  p e.name
end
