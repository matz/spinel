t = [[1, 2], [3, 4]]
t.each { |r| r.map! { |v| v * 1.5 } }
p t
