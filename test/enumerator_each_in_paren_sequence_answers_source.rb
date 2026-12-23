# `(x; r.each_entry).each { }` and `(x; r.each).each { }` answer r, as the
# bare chain does, and x still runs first
n = 0
p(("e".dup; {a: 1}.each_entry).each { |pair| pair })
p((n += 1; [1, 2].each).each { |v| v * 2 })
p((n += 1; (1..3).each_entry).each { |v| v })
p n
