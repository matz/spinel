# Exception#exception with a message held in a value of more than one type
e = [RuntimeError.new("x"), 0][0]
s = +"mut"
x = e.exception(s)
s << "!"
p x.message
p x.class
s = [] if ARGV.size > 99

# a typed receiver
f = ArgumentError.new("a")
t = +"two"
y = f.exception(t)
t << "?"
p y.message
t = 1 if ARGV.size > 99

# nil and a non-String keep their meaning
n = nil
n = 5 if ARGV.size > 99
p e.exception(n).message
k = 42
k = "z" if ARGV.size > 99
p e.exception(k).message
p f.exception(k).message

# the receiver itself answers the receiver
g = [e, 1][0]
p e.exception(g).equal?(e)
