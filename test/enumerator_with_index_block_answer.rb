# Enumerator#with_index { } answers what the Enumerator's each answers: a
# generator's value, the String for each_char, the mapped Array for map.
# A generator's elements are pulled as the block asks for them, so a break
# ends an endless one, and its `y.yield` answers the block's value.
g = Enumerator.new { |y| y << 1; y << 2; :done }
p g.with_index { |x, i| }
p g.with_index(1) { |x, i| }
p g.each_with_index { |x, i| }
p g.with_index { |x, i| break [x, i] if i == 1 }
seen = []
p g.with_index(10) { |x, i| seen << [x, i] }
p seen

n = Enumerator.new do |y|
  k = 0
  loop { y << k; k += 1 }
end
p n.with_index { |x, i| break x * 10 if i == 3 }

f = Enumerator.new do |y|
  a = y.yield(1)
  b = y.yield(2)
  [a, b]
end
p f.with_index { |x, i| x * 100 + i }

e = Enumerator.new do |y|
  begin
    y << 1
    y << 2
  ensure
    puts "ensure"
  end
  :e
end
p e.with_index { |x, i| }
p e.with_index { |x, i| break :broke }

# each_char.each_with_index { } answers the String
s = +"abc"
p "abc".each_char.each_with_index { |c, i| }
p s.each_char.each_with_index { |c, i| }
p s.each_char.each_with_index { |c, i| break [c, i] if c == "b" }
r = []
s.each_char.each_with_index { |c, i| r << "#{c}#{i}" }
p r
p s.each_char.with_index(1) { |c, i| }
t = "a\nb\n"
p t.each_line.each_with_index { |l, i| }
q = []
t.each_line.each_with_index { |l, i| q << [l, i] }
p q

# other Enumerators keep their answers
p [1, 2].each.with_index { }
p [1, 2, 3].map.with_index { |x, i| x * i }
p [1, 2, 3].select.with_index { |x, i| i > 0 }
p({a: 1}.each.with_index { })
p [1, 2, 3].each_slice(2).with_index { |a, i| }
