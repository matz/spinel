# The Enumerator a Range's blockless each answers has none of Array's join,
# last, at, flatten, values_at, sample or fetch: the call raises NoMethodError.
p(([1, 2].each.join("-") rescue $!.class))
p(([1, 2].map.join("-") rescue $!.class))
p(([1, 2].each_with_index.join("-") rescue $!.class))
p(((1..2).each.join("-") rescue $!.class))
p(([1, 2].each.join rescue $!.class))
e = [1, 2].each
p((e.join(",") rescue $!.class))
p [1, 2].each.to_a.join("-")
p(((1..2).each.join("-") rescue $!.class))
p(((1..3).each.last rescue $!.class))
p(((1..3).each.at(0) rescue $!.class))
p(((1..3).each.flatten rescue $!.class))
p(((1..3).each.values_at(0) rescue $!.class))
p(((1..3).each.sample rescue $!.class))
p(((1..3).each.fetch(0) rescue $!.class))
p(((1..3).each.compact rescue $!.class))
p(((1..3).each[0] rescue $!.class))
p (1..3).each.to_a.join("-"), (1..3).each.sum, (1..3).each.map { |x| x * 2 }, (1..3).each.first
