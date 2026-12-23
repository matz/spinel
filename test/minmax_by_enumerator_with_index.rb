a = [3, 1, 2]
p a.minmax_by.with_index { |x, i| -x }
p a.minmax_by.with_index(5) { |x, i| i }
p a.minmax_by.each_with_index { |x, i| -x }
p [5, 6, 7, 8].minmax_by.with_index { |x, i| i % 2 }
en = a.minmax_by
p en.with_index { |x, i| x * 10 + i }
p [4, 9, 4, 9, 1].minmax_by.with_index { |x, i| x }
e2 = [4, 9, 4, 9].minmax_by
p e2.with_index { |x, i| x }
e3 = [2, 7, 7].minmax_by
p e3.with_index { |x, i| 0 }
h = {a: 3, b: 1, c: 2}
p h.minmax_by.with_index { |(k, v), i| v }
p h.minmax_by.each { |k, v| v }
hm = h.minmax_by
p hm.with_index { |(k, v), i| -v }
fi = a.find_index
p fi.with_index { |x, i| i == 2 }
fi2 = a.find_index
p fi2.with_index { |x, i| x > 5 }
begin
  e4 = [3, 1, 2].minmax_by
  e4.with_index { |x, i| i > 0 }
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
