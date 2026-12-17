# reverse_each with a block on an Enumerator held in a local answers the
# Enumerator, as the chained form does.
e = [1, 2, 3].each
p e.reverse_each { |x| print x }
e = [1, 2, 3].each_with_index
p e.reverse_each { |x, i| print x, i }
e = [1, 2, 3].map
p e.reverse_each { |x| x }
e = (1..3).each
p e.reverse_each { |x| x }
p (0; [1, 2, 3].each).reverse_each { }
p [1, 2, 3].each.reverse_each { }
e = [1, 2, 3].each
p e.reverse_each { }.equal?(e)
p e.each_entry { }
r = e.reverse_each { |x| break x * 10 if x == 2 }
p r
