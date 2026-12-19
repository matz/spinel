# A Method made on a local that holds an empty Array literal and, on
# another path, a Hash literal binds the value the local holds.
x = []
p x.method(:size) == x.method(:length)
p x.method(:size).hash == x.method(:length).hash
p({ x.method(:size) => 1 }[x.method(:length)])
m = x.method(:size)
p m.call
x = { a: 1 } if ARGV.size > 99
y = {}
p y.method(:size).call
y = [1, 2] if ARGV.size > 99
