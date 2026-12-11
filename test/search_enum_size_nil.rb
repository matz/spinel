# The blockless find, detect, take_while and drop_while answer an Enumerator
# with no size, as CRuby's do, and so does one built on it or on find_index
a = [3, 1, 2]
p a.find.size
p a.detect.size
p a.take_while.size
p a.drop_while.size
p({a: 1}.find.size)
p (1..5).detect.size
p a.find.with_index.size
p a.find.each_with_index.size
p a.detect.each_slice(2).size
p a.find_index.with_index.size
e = a.find
p e.size
p e.with_index { |x, i| i == 1 }
p a.select.size
p a.map.with_index.size
