# to_h with a block over an empty Array literal: the block's key has no type
# to settle to, and the Hash it answers is the boxed-key one, which answers
# every Enumerable call. The call was left untyped, the Hash boxed, and
# filter_map, flat_map and min_by on it raised NoMethodError.
h = [].to_h { |w| [w, w.size] }
p h.filter_map { |k, v| k }
p h.flat_map { |k, v| [k] }
p h.min_by { |k, v| v }
p h.each_with_object([]) { |(k, v), a| a << k }
p h.group_by { |k, v| v }
p h.partition { |k, v| v > 1 }
p h.tally
g = ["ab"].to_h { |w| [w, w.size] }
p g.filter_map { |k, v| k }
p g.tally
