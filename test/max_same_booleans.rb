# max, min, minmax and sort of values that take Object's <=>, which is 0 for equal ones
def t
  p yield
rescue ArgumentError => e
  puts e.message
end
a = [true, true]
b = [1 == 1, 2 == 2, 3 == 3]
t { [true, true].max }
t { [false, false].min }
t { a.max }
t { a.min }
t { a.minmax }
t { a.sort }
t { a.max(1) }
t { a.min(2) }
t { b.max }
t { [[true, 1], [true, 2]].max }
t { [nil, nil].max }
t { [true, false].max }
t { [false, true].sort }
t { [nil, true].max }
t { a.dup.push(1).max }
h = { a: 1 }
t { [h, { a: 1 }].max }
t { [h, { a: 2 }].max }
t { [1..2, 1..2].min }
t { [1..2, 1..3].min }
