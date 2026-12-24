x = [1, 2].values_at(5, 0)
p x
p x.map { |e| e.nil? }
p x.map { |e| e.nil? ? :nil : e }
p [1, 2, 3].values_at(1..5).map(&:nil?)
