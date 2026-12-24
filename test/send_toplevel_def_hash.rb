def hash = 42
x = [3, :a].map { |v| v.send(:hash) }
p x
