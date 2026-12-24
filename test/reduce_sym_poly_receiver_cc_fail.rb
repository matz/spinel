class G; def reduce(a = nil, b = nil) = "G #{a.inspect} #{b.inspect} #{block_given?}"; end
def pick(i) = i == 0 ? [[1], [2]] : G.new
x = pick(0)
p x.reduce([], :concat)
