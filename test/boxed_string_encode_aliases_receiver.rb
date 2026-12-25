x = +"abc"
x2 = [x, 1].first
y = x2.encode
y << "Z"
p x2, y
