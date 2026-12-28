# What a walk of a Lazy whose last stage is each_with_object answers.
r = [5, 6].lazy.with_object([])
p r.each_with_index { |(x, m), i| m << x }
p r.each { |x, m| m << x }
s = [5, 6].lazy.map { |x| x }
p s.each_with_index { |x, i| x }.class
p s.each { }
p [5, 6].lazy.each_with_index { }.class
p s.with_index.each_with_index { |x| x }.class, s.with_index.each { }
p s.with_object(1).map { |x, m| x }.each { }, s.with_object(1).map { |x, m| x }.each_with_index { }.class
p s.with_object(:m).with_index { }.each { }
p s.with_object(:m).each_with_object(:n).each { }
