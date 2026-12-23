t = [[1, 2], [3, 4]]
h = { a: t }
h[:a].each { |r| r.unshift(1.5) }
p t
