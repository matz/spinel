def indexed(obj) = obj.each_with_index.map { |item, i| [i, item] }
p indexed([2, 3]), indexed({a: 4}), indexed(5..6)
p indexed("ab".each_char), indexed([7, 8].to_enum)
p [1, 2, 3].to_enum.with_index(4).to_a
p (1..6).step(2).to_a, ("a".."d").step(2).to_a
p (2..5).find_index(4), (2..5).last(2)
p "a".upto("c").to_a, [1, 2].inject(:+)
p [1, "a", [], {}, 1..2].map { |v| v.then { |x| x.class } }
