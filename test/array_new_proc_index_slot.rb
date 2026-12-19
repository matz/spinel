p Array.new(3, &proc { |i| i * 2 })
p Array.new(2, &proc { |i| i })
p Array.new(2) { |i| i + 3 }
p Array.new(2, &proc { |i| i.zero? ? nil : i + 1 })
p [3, 5].each_with_index.map { |n, i| n + i }
