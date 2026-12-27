# reverse_each without a block on a Range open at either end
def msg
  p yield
rescue TypeError => e
  puts e.message
end
e = (..3).reverse_each
p e, e.take(2), e.first(3), e.size, e.next, e.next
p (...3).reverse_each.lazy.map { |x| x * 2 }.first(2)
r = [(..3), 1][0]
p r.reverse_each, r.reverse_each.first(2)
e = (1..).reverse_each
p e
msg { e.next }
msg { e.first(1) }
msg { e.size }
msg { (1..).reverse_each { } }
r = [(1..), 1][0]
p r.reverse_each
msg { r.reverse_each.next }
r = [("a"..), 1][0]
p r.reverse_each
msg { r.reverse_each.next }
p (1..3).reverse_each, (1..3).reverse_each.to_a
msg { ("a".."e").bsearch }
