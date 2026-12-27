# The rendering of a boxed receiver's Method asks whether a class value is a
# module, in a program that holds no class value at all.
def pick(i) = [1, "a", nil][i]
m = pick(0).method(:to_s)
p m.call, m.name
p pick(1).method(:nil?), pick(1).method(:nil?).call
p pick(2).method(:nil?).call
