def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

# the nil is the second operand
a = [3, 1]
a[3] = 5
try { a.inject(:+) }
try { a.inject(10, :+) }
try { a.reduce(:-) }
try { a.inject(:*) }
try { a.inject(:|) }
try { a.inject(:<<) }

# the nil is the first, and with nothing after it the answer
b = [1]
b.clear
b[1] = 4
try { b.inject(:+) }
try { b.inject(:-) }
try { b.inject(2, :+) }
b.pop
p b
try { b.inject(:+) }

# a Float Array
f = [1.5, 2.5]
f[3] = 5.0
try { f.inject(:+) }
try { f.inject(1.0, :*) }

# without the nils
a.compact!
f.compact!
try { a.inject(:+) }
try { a.inject(2, :*) }
try { f.reduce(:+) }

# shifts
try { [123, 70].inject(:>>) }
try { [-5, 70].inject(:>>) }
try { [5, -2].inject(:<<) }
try { [5, -2].inject(:>>) }
try { [3, 2, 1].inject(1, :<<) }

# the operator's name known only at run time
[:+, :*, :-].each { |op| try { a.inject(op) } }
c = [3, 1]
c[3] = 5
[:+, :*, :-].each { |op| try { c.inject(op) } }
