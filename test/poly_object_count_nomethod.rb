# count on a plain Object: it has no count, a NoMethodError
o = ARGV.size > 9 ? [1] : Object.new
begin
  o.count("a")
  p :no_raise
rescue NoMethodError => e
  p e.class
  puts e.message
end
p [1, 1, 2].count(1)
