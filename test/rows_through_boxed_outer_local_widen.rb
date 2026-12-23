# Rows of an Array local reached through a boxed element read of a literal
# holding the local (`[a1, nil][0]`) widen for what is stored into them, as
# rows reached through the local itself do
a1 = [[1, 2], [3, 4]]
[a1, nil][0].each { |r| r.unshift(1.5) }
p a1
b1 = [[1, 2], [3, 4]]
x = [b1, nil][0]
x[0] << "s"
p b1
c1 = [[1, 2], [3, 4]]
[c1, 0][0].each { |r| r[0] = :k }
p c1
