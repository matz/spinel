# An element store of another kind into a typed Array reached as an element
# of a general container stores into that Array itself, which widens where
# it is built: the Array the program holds by its own name takes the value
# and stays the same object.
a = [1]
b = [a, 1]
b[0][0] = "s"
p a, b[0].equal?(a)
c = [1]
[c, 1][0][1] = "s"
p c
d = [1]
[d, 1][0][0] = 2.5
p d
e = [1.5]
[e, 1][0][0] = :k
p e
f = [1]
{k: f, j: 2.5}[:k][0] = "s"
p f
g = [1]
[[g], 1][0][0][0] = "s"
p g
A = [1]
[A, 1][0][0] = "s"
p A
$a = [1]
[$a, 1][0][0] = "s"
p $a
h = [1]
[h, 1][0][0, 1] = ["s"]
p h
i = [1]
[i, 1][0].fill("s")
p i
j = [1]
k = [j]
k[0][0] = "s"
p j, k
l = [1]
[l, 1][0][0] = 2
p l
