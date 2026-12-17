# each on a blockless bsearch Enumerator held in a slot of more than one
# type runs the search: it answers the element found.
v = [1, 3, 5, 7, 9, 11].bsearch
v = nil if ARGV.size > 99
p v.each { |w| w >= 8 }
seen = []
p v.each { |w| seen << w; 7 <=> w }
p seen
p v.each { |w| w > 100 }
p v.each { |w| true }
u = [1, 3, 5, 7, 9, 11].bsearch
u = 1 if ARGV.size > 99
p u.each { |w| w >= 4 }
p v.size
r = v.each { |w| break w * 10 if w == 7; w >= 8 }
p r
