# An Enumerable call on a local that only holds `{}`, read through
# parentheses whose last statement is the local, answers as on the local.
h = {}
o = []
(nil; h).each_entry { |e| o << e }
p o

g = {}
p (nil; g).each_slice(2).to_a
p ((1; g)).minmax

k = {}
o2 = []
(puts "first"; k).each_entry { |e| o2 << e }
p o2, k.size

m = {}
(nil; m)[:a] = 1
p m
