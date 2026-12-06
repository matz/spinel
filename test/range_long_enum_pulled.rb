# spinel: int64
# A blockless reverse_each, each, each_slice or each_cons over an Integer
# Range too long to list yields its members as they are pulled.
def pass(x) = x
p pass(0..9223372036854775807).each_slice(2).first(2)
p pass(-9223372036854775808..9223372036854775807).each_slice(2).first(2)
p pass(0..9223372036854775807).reverse_each.first(3)
p pass(-9223372036854775808..9223372036854775807).reverse_each.first(3)
p pass(-9223372036854775808...9223372036854775807).reverse_each.first(2)
p pass(0..9223372036854775807).each.first(2)
p pass(0..9223372036854775807).each_cons(3).first(2)
p pass(0..1099511627776).reverse_each.size
p pass(0..10).reverse_each.size
p pass(-9223372036854775808..9223372036854775807).reverse_each.size
e = pass(9223372036854775800..9223372036854775807).reverse_each
p e.next, e.next
p pass(1..5).reverse_each.first(3)
p pass(1..5).each_slice(2).to_a
big = pass(-9223372036854775807..-9223372036854775807 + 16777220)
p big.each_slice(16777219).map(&:size)
p big.reverse_each.first(2)
