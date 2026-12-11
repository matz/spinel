# Hash#find_all is Enumerable's: its blockless Enumerator's with_index and
# each_with_index answer the kept [k, v] pairs as an Array, where Hash#select
# and Hash#filter answer a Hash
h = {a: 1, b: 2}
p(h.find_all.with_index { |(k, v), i| i == 0 })
p(h.find_all.each_with_index { |(k, v), i| i == 0 })
p(h.find_all.each_with_index { |kv, i| i == 1 })
p(h.find_all.with_index(1) { |kv, i| i == 1 })
e = h.find_all
p(e.with_index { |kv, i| i == 0 })
p(h.select.with_index { |(k, v), i| i == 0 })
p(h.filter.each_with_index { |(k, v), i| i == 0 })
p(h.reject.with_index { |(k, v), i| i == 0 })
