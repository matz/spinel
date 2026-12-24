# with_index / each_with_index on an Enumerator read out of a mixed Array:
# the element is what the Enumerator yields, whatever the block does with it.
h = { k: +"a", j: +"b" }
[h.each_value, []][0].with_index { |q, i| q << "!" }
p h
[h.each_value, [1]][0].with_index(1) { |q, i| q.concat(i.to_s) }
p h
r = [h.each_key, nil][0].each_with_index { |k, i| p [k, i] }
p r.class
s = [[+"x", +"y"].each, 0][0].with_index { |q, i| q << "?" * (i + 1) }
p s
