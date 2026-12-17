# Blockless find_index, sort_by and each_entry on a Range held in a local that may hold another value answer an
# Enumerator over the Range, under the method's own name.
s = "a".."c"
s = nil if ARGV.size > 99
p s.public_send(:find_index)
p s.find_index
p s.find_index.with_index.to_a.size
t = 1..3
t = "x" if ARGV.size > 99
p t.find_index
p t.find_index.each { |x| x == 2 }
p s.sort_by
p s.sort_by.each { |x| -x.ord }
p s.each_entry
p t.sort_by
f = (1..)
f = nil if ARGV.size > 99
p f.find_index.each { |x| x == 4 }
p (1..5).find_index.each { |x| x > 9 }
