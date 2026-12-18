# map!.with_index on a local that names the same Array as another (and on
# one that may also be nil): map! writes each answer as it goes, so a later
# call of the block reads it, and the other name sees the change.
f = [1.0, 2.0]
x = f
x.map!.with_index { |e, i| i == 0 ? 0.5 : f[0] + e }
p f
f = [1.0, 2.0]
x = f
x = nil if ARGV.size > 99
x.map!.with_index { |e, i| i == 0 ? 0.5 : f[0] + e }
p f
g = [1.0, 2.0]
y = g
y = nil if ARGV.size > 99
y.map!.with_index { |e, i| i == 0 ? "a" : e }
p g
f = [1.0, 2.0]
x = f
x.map!.with_index { |e, i| i == 0 ? "a" : e }
p f, x
g = [1, 2]
g.map!.with_index { |e, i| i == 0 ? "b" : e }
p g
f = [1.0, 2.0]
x = f
x.map!.with_index { |e, i| i == 0 ? 0.5 : e }
p f
x.map! { |e| e * 2 }
p f, x.equal?(f)
