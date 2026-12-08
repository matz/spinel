def t
  yield
rescue Exception => e
  p [e.class, e.message]
end
t { (0..1).send(:initialize, 1, 3) }
t { (0..1).send(:initialize, 1, 3, true) }
a = Range.allocate
p a, a.class, a.frozen?
t { a.send(:initialize) }
t { a.send(:initialize, 1) }
t { a.send(:initialize, 1, 3, 5, 7) }

o1 = Object.new
o2 = Object.new
t { a.send(:initialize, o1, o2) }
a.send(:initialize, 1, 5)
p a, a.frozen?, a.to_a, a == (1..5)
t { a.send(:initialize, 1, 5) }
b = Range.allocate
b.send(:initialize, 0, 3, true)
p b, b.to_a
c = Range.allocate.dup
p c, c.frozen?
c.send(:initialize, 2, 3)
p c
p Range.allocate.clone.frozen?
