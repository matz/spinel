# Indexed walks must keep the side effects of a nil-typed block tail
# (puts), even when the caller discards the result.
h = { a: 1, b: 2 }
h.map.with_index { |(k, v), i| puts "#{i}:#{k}" }
h.each.with_index { |(k, v), i| puts "#{i}=#{v}" }
[10, 20].map.with_index { |v, i| puts "#{i}->#{v}" }
