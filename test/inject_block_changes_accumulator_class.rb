p [1, 2].inject("s") { |x, y| y }
p [1, 2].inject(0) { |x, y| x.to_s + y.to_s }
p [1, 2].reduce(:x) { |acc, y| acc.to_s }
p ["a"].inject("ng") { |x, y| [x] }
p [1, 2, 3].inject(0) { |s, x| s + x }
p [1.5, 2].inject(0) { |s, x| s + x }
p %w[a b].inject("") { |s, x| s + x }
p [1, 2].inject(true) { |a, x| a && x > 0 }
p [3, 4].inject(:a) { |a, x| x.even? ? :b : a }
p [1, 2].inject([]) { |x, y| x.size + y }
p [1].inject([0]) { |x, y| x.first.to_s }
p [1, 2].inject({}) { |h, y| h.size + y }
p [1, 2, 3].inject([]) { |a, x| a << x }
p [1, 2].reduce([]) { |a, x| a + [x.to_s] }
p (1..2).inject(0) { |x, y| x.to_s + y.to_s }
p({a: 1, b: 2}.inject(0) { |s, (k, v)| s.to_s + k.to_s })
p [1, 2].inject { |x, y| x.to_s + y.to_s }
p [1, 2].each_with_index.inject(0) { |s, (x, i)| s.to_s + x.to_s }
p [1.5, 2.5].inject(0) { |s, x| s.to_s + x.to_s }
p [:a, :b].inject(:x) { |s, x| s.to_s + x.to_s }
p [1, 2].inject(0) { |s, x| x.even? ? s.to_s : s + x }
