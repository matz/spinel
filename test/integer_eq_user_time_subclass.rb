class T2 < Time; def ==(o) = true; end
t = T2.at(100)
xs = [t, 3, nil]
p xs.count(t)
p xs[1] == xs[0]
