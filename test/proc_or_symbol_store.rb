f = :dead if ARGV.length == 9123; f = proc { |x| x.store(0, "v") }
h = {a: 1}
f.call(h)
p h
