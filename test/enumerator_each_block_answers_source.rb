# each with a block on the Enumerator a blockless each or each_entry
# gives answers what the source's each answers: the source itself

p (1..3).each.each { |x| x }
p (1..3).each_entry.each { |x| break [] if x > 5 }
p (1..3).each_entry.each { |x| x }
p (1..3).each.each { |x| break [] if x > 5 }
p (1..3).each.each.each { |x| x }
p (1..3).each.each { |x| break x * 10 if x == 2 }

r = (2..4)
p r.each.each { |x| x }
p r.each_entry.each { |x| break :out if x > 3 }

p [1, 2].each.each { |x| x }
p [1, 2].each_entry.each { |x| break [] if x > 5 }
p({a: 1, b: 2}.each.each { |k, v| v })
p({a: 1}.each_entry.each { |pair| pair })

sum = 0
v = (1..4).each.each { |x| sum += x }
p v, sum
