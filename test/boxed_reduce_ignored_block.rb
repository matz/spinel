class G; end
x = [[[1], [2]], G.new][0]
p x.reduce([], :concat) { }
p x.inject([], :concat) { raise "unused" }
p x.reduce([], :concat)
numbers = [[1, 2, 3], G.new][0]
p numbers.reduce(4, :+) { raise "unused" }
p numbers.inject(4) { |a, b| a - b }
p (1..3).inject(2, :*) { raise "unused" }
