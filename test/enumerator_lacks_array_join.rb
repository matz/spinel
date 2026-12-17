# A typed Enumerator from a blockless each, map or each_with_index has none
# of Array's join, index or reverse: the call raises NoMethodError
p(([1, 2].each.join("-") rescue $!.class))
p(([1, 2].map.join("-") rescue $!.class))
p(([1, 2].each_with_index.join("-") rescue $!.class))
p(([1, 2].each.reverse rescue $!.class))
p(([1, 2].each.index(1) rescue $!.class))
p(([1, 2].each_with_index.reverse rescue $!.class))
e = [1, 2].each
p((e.join rescue $!.class))
p e.count, e.sort, e.uniq, e.sum, e.include?(2)
