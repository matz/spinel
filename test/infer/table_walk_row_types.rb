def mul(a, b) = a.map { |r| b.map { |c| r.zip(c).sum { |x, y| x * y } } }
p mul([[1, 2], [3, 4]], [[1, 3], [2, 4]])
def times(a, b) = a.map { |r| r.zip(b).sum { |x, y| x * y } }
p times([[1, 2], [3, 4]], [5, 6])
def doubled(a) = a.map { |r| r.sum { |x| x * 2 } }
p doubled([[1, 2], [3, 4]])
def plus_one(a) = a.map { |r| r.map { |x| x + 1 } }
p plus_one([[1, 2], [3, 4]])
