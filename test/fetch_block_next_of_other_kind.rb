# fetch's block with a `next` of another kind than its tail: the call
# answers either, the element or the block's value.
p([10, 20, 30].fetch(1) { |i| next 0.1r if ARGV.size > 99; i * 100 })
p([10, 20, 30].fetch(7) { |i| next 0.1r if ARGV.size > 99; i * 100 })
p([10, 20, 30].fetch(7) { |i| next 0.1r if i > 5; i * 100 })
p(%w[a b].fetch(5) { |i| next i if i > 3; "z" })
h = { a: 1, b: 2 }
p(h.fetch(:a) { |k| next "none" if ARGV.size > 99; 0 })
p(h.fetch(:c) { |k| next "none" if k == :c; 0 })
p(h.fetch(:d) { |k| next 1.5 if ARGV.size > 99; 0 })
