[0, 8, 9, 17, 18].each do |n|
  a = Array.new(n) { |i| i }
  p a.map { |i| i * 2 }
  p a.collect { |i| i.odd? }
  p a.select { |i| i < 2 }
  h = {}
  a.each { |i| h[i] = i + 1 }
  p h.map { |k, v| k + v }
end

a = Array.new(9) { |i| i }
p(a.map do |i|
  a << 9 if i == 0
  i
end)
p(a.map do |i|
  a.pop if i == 0
  i
end)
p(a.map { |i| break :stopped if i == 2 })
