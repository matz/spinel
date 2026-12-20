# a Range#bsearch block that may answer a String answers nil as "not found"
p((0..3).bsearch { |x| "a" if ARGV.any? })
v = ARGV.any? ? "a" : nil
p((0..3).bsearch { |x| v })
p((..0).bsearch { |x| "a" if ARGV.any? })
p((0..10).bsearch { |x| x >= 4 ? true : ("s" if ARGV.any?) })
begin
  (0..3).bsearch { |x| "a" if ARGV.empty? }
rescue TypeError => e
  puts e.message
end
begin
  (0..3).bsearch { |x| "a" }
rescue TypeError => e
  puts e.message
end
