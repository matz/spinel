# each with a block on a generator Enumerator held in a boxed slot: the
# generator's y.yield answers what the block answers, and each answers the
# generator body's value, as for a typed one (a blockless take_while and
# drop_while are such generators).
e = Enumerator.new { |y| a = y.yield(1); b = y.yield(2); [a, b] }
e = :sym if ARGV.size > 99
p e.each { |x| x * 10 }
pr = proc { |x| x + 1 }
p e.each(&pr)
t = [1, 2, 3, 1].take_while
t = :sym if ARGV.size > 99
p t.each { |x| x < 3 }
d = [1, 2, 3, 1].drop_while
d = :sym if ARGV.size > 99
p d.each { |x| x < 2 }
# several values a step
m = Enumerator.new { |y| r = y.yield(1, 2); s = y.yield(3, 4); [r, s] }
m = :sym if ARGV.size > 99
p m.each { |a, b| a + b }
p m.each { |a| a }
# a captured local written by the block, and break
n = 0
g = Enumerator.new { |y| 3.times { |i| y << i }; :done }
g = :sym if ARGV.size > 99
p g.each { |x| n += x }
p n
w = Enumerator.new { |y| loop { y.yield 7 } }
w = :sym if ARGV.size > 99
p w.each { |x| break x * 2 }
# an exception out of the block
begin
  e.each { |x| raise "stop at #{x}" }
rescue => ex
  p ex.message
end
# a plain Array in the slot still walks inline
a = [[4, 5], 7][ARGV.size]
p a.each { |x| x }
