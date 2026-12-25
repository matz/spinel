# Class methods the compiler spells by another name of their builtin
# (Marshal.restore is Marshal.load, Thread.start and fork are Thread.new),
# called on a value that holds the builtin among other modules.
m = [Marshal, Math][0]
s = m.dump([1, 2])
p m.restore(s), m.load(s)
t = [Thread, Math][0]
p t.start { 1 }.value, t.fork { 2 }.value
begin
  [Marshal, Math][1].restore(s)
rescue NoMethodError => e
  puts e.message
end
