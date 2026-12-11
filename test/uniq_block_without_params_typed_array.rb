# uniq / uniq! with a block that names no parameter keys an Integer, Float,
# String or Symbol Array by the block's value. The block was dropped and the
# elements deduplicated by themselves.
FIRST = :first_sym

p [1, 2].uniq { :first_sym }
p [1, 2].uniq { 1 }
p %w[a b].uniq { 0 }
p [1.5, 2.5].uniq { nil }
p [:a, :b].uniq { 1 }
p [1, nil, 3].uniq { 1 }
p [nil, 1, 3].uniq { 1 }
i = 0
p [1, 2, 3, 4].uniq { (i += 1) / 2 }
a = [1, 1, 2]
p a.uniq! { 7 }
p a
b = [5]
p b.uniq! { 7 }
p [1, 2, 3].uniq { |x| x.odd? }
