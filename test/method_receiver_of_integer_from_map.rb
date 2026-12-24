ms = [3, 4].map { |x| x.method(:+) }
p ms[0].receiver, ms[1].receiver
