# first and last of an Array read no block, as CRuby ignores one
a = [1, 2, 3]
p a.first { 1 }
p a.first(2) { 1 }
p a.last { 1 }
p [].first { 1 }
p a.first(&:odd?)
