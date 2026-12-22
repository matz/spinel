# Exception#exception on a boxed exception holds a String message as its
# object, whatever expression gives it, as the typed receiver does
e = [RuntimeError.new("x"), 0][0]
s = +"mut"
x = e.exception((1; s))
s << "!"
p x.message
y = e.exception(s)
s << "?"
p y.message, x.message
t = +"t"
z = e.exception([t].first)
t << "u"
p z.message, z.class, e.message
