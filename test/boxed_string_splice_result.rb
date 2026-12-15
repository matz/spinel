# Both splice forms return the assigned String, even through a boxed slot.
a = [+"old"]
s = +"one"
t = +"two"
x = [(a[0, 1] = s), 42]
y = [(a[0..0] = t), false]
p x[0].equal?(s), y[0].equal?(t)
s << "!"
t << "?"
p x, y, a
