# a Range ending at Float::INFINITY is endless as an Enumerator source
e = (1..Float::INFINITY).each
p e.first
p e.first(3)
p e.take(3)
p (1..Float::INFINITY).each.first
p (1..Float::INFINITY).first(2)
p (1..Float::INFINITY).each.lazy.map { |x| x * 2 }.first(2)
p (1..Float::INFINITY).each.next
p (1..Float::INFINITY).each_slice(2).first(2)
p (1..Float::INFINITY).each.find { |x| x > 4 }
r = (1..Float::INFINITY)
p r.each.first(2)
p r.each.take(2)
p (1..Float::INFINITY).each.first(3)
p (1..Float::INFINITY).each.take(3)
