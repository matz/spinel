# Which exception a wrong argument raises, and its message
def t
  p yield
rescue TypeError, IndexError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
t { [1, 2, 3].zip(Object.new) }
t { [1, 2].zip([3, 4], Object.new) }
t { (1..2).zip(Object.new) }
t { { a: 1 }.zip(Object.new) }
o = Object.new
def o.each
  yield 7
  yield 8
end
t { [1, 2].zip(o) }
t { ("a".."e").bsearch }
t { ("a".."e").bsearch { true } }
t { "abc".dup.setbyte(-5, 97) }
t { "abc".dup.setbyte(3, 97) }
s = +"abc"
t { s.setbyte(-3, 65) }
p s
