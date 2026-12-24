a = [1, 2, 3]
r = []
a.each { |x| a = [9, 9, 9, 9]; r << x }
p r
