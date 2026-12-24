class Array; def index(v = nil) = (block_given? ? yield(v) : :own); end
a = [3, 2, 1]
p a.index(2) { |x| x == 3 }
p a.index(2)
