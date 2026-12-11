# A Hash's String key read in a block whose parameter the analysis widened
# to a boxed slot goes into an Array literal as a String box.
d = Hash.new(0)
"hello".each_char { |c| d[c] += 1 }
puts d.sort_by { |k, v| [-v, k] }.first(3).inspect, d.default
puts d.sort_by { |k, v| [-v, k] }.inspect, d.default
