a = [5]
a.insert(0, 1, a.length)
p a

b = [1.5]
b.insert(0, 0.5, b.length.to_f)
p b

s = ["z"]
s.insert(0, "a", "len=#{s.length}")
p s

n = [10, nil]
n.insert(0, nil, n.length)
p n
