# spinel: int64
# A blockless reverse_each on an Integer Range walks back from its end as
# it is pulled: a beginless one goes down without end, and an endless one
# has no end to start from, CRuby's "can't iterate from NilClass" (the two
# answered each other's exception).
def any(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

any(1.5..2.5)
t { any(1..).reverse_each.first(3) }
t { any(..5).reverse_each.first(3) }
t { any(...5).reverse_each.first(3) }
t { any(..-9223372036854775807).reverse_each.first(2) }
t { any(1..4).reverse_each.first(3) }
t { any(1.0..2.0).reverse_each.first(3) }
t { any(..5).reverse_each.size }
t { e = any(..2).reverse_each; [e.next, e.next, e.next] }
# a Range held in a local, typed an Integer Range
r = (1..)
t { r.reverse_each.first(3) }
r = (..5)
t { r.reverse_each.first(3) }
r = (...0)
t { r.reverse_each.first(2) }
t { x = []; any(1..).reverse_each { |i| x << i; break }; x }
