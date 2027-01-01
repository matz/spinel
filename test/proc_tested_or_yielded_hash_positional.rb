# A Hash that `===`, a pattern test or an iterator hands to a proc is a
# positional argument, not the proc's keywords, whatever the receiver is.
pr = proc { |y = 7, **k| p [y, k]; 1 }
lm = lambda { |y = 7, **k| p [y, k]; 1 }
h = { a: 1 }
s = { "a" => 1 }
pr === h
pr === { a: 1 }
pr === s
lm === h
pr.===(h)
pr.===(a: 1)
pr === 3
pr === {}
case h when pr then p :matched end
case h when 5, lm then p :matched end
def given(&b) = b === { a: 1 }
given { |y = 7, **k| p [y, k] }

held = [pr, 1][0]
held === h
held.call(h)
held.call(a: 1)
held === 4

a = [{ a: 1 }]
p a.any?(pr), a.all?(lm), a.none?(pr), a.one?(pr), a.grep(pr)
b = [a, 1][0]
b.each(&pr)
b.map(&pr)
b.each_with_object({ m: 1 }) { |x, y = 7, **k| p [x, y, k] }

# the keywords of a later call are its own
pr === h
pr.call(b: 2)
pr.call
only = proc { |k: 3| p k }
only === h
only.call(k: 4)
