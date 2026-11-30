# A boxed value's method(:m) raises NameError for a missing m in a program
# that calls unicode_normalize, whose package requires its own files.
def try_bind(v, tag)
  m = v.method(:zz)
  puts "#{tag}: bound #{m.name}"
rescue NameError => e
  puts "#{tag}: #{e.class} #{e.message} #{e.name.inspect}"
end

[nil, 1, "s", [1]].each_with_index { |v, i| try_bind(v, i) }
p "é".unicode_normalize == "é"
