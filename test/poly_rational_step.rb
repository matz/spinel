# step on a Rational held in a box (a variable that also holds nil or
# another kind): the Rational's own step, as on a typed one.
x = nil
p (x = 1r / 2).step(2, 1r / 2).to_a
(x = 1r / 2).step(2, 1r / 2) { |v| p v }
p x

v = [1r / 2, 1][0]
p v.step(2, 1r / 2).to_a
p v.step(2).to_a
w = [1r / 3, "a"][0]
w.step(1, 1r / 3) { |q| p q }
p w.step(1, 1r / 3) { }
n = [3r / 2, 1.5][0]
p n.step(0, -1r / 2).to_a
p n.step(by: 1r / 2, to: 3).to_a
e = [1r / 2, 2][0]
p e.step(3).first(2)
k = [1, 1r / 2][0]
p k.step(2, 1r / 2).to_a
f = [1.5, 1r / 2][0]
p f.step(2.5, 0.5).to_a
