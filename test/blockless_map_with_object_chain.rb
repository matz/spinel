# a blockless map, select, reject, filter_map or flat_map chained straight
# into with_object / each_with_object { } walks the elements into the memo
p [4, 5].map.with_object([]) { |v, acc| acc << v }
p (1..3).map.each_with_object([]) { |v, acc| acc << v }
p [4, 5].map.each_with_object([]) { |v, acc| acc << v }
p [4, 5].select.with_object([]) { |v, acc| acc << v }
p [4, 5].reject.with_object([]) { |v, acc| acc << v }
p [4, 5].filter_map.with_object([]) { |v, acc| acc << v }
p [4, 5].flat_map.with_object([]) { |v, acc| acc << v }
p (1..3).map.with_object([]) { |v, acc| acc << v }
p 3.times.map.with_object([]) { |v, acc| acc << v }
p [4, 5].map.with_object({}) { |v, h| h[v] = v * 2 }
p %w[x y].map.each_with_object([]) { |s, acc| acc << s.upcase }
p [1.5, 2.5].map.with_object([]) { |v, acc| acc << v * 2 }
p [4, 5].map.with_object([]) { |v, acc| break 9 if v == 5; acc << v }
[4, 5].map.with_object([]) { |v, acc| puts v }
