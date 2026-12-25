# an Array index of a boxed String or Array converts through the program's to_int
class Object; def to_int = 1; end
i = [[], 1][0]
a = [[10, 20], nil][0]
s = ["hello", nil][0]
p a[i]
p a.slice(i)
p s[i]
p s.slice([1])
