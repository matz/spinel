# A lazy chain whose receiver is a sequence ending in the blockless
# `lazy` (`(f; e.lazy).map { }`) is read as the chain it is; the
# statements before it run first, in order, nested or not.
g = (Object.new; (Object.new; [Enumerator, ("emi".dup; 1)])[(Object.new; 0)]).new do |y|
end
p (Object.new; (Object.new; (Object.new; ("emi".dup; g).lazy).map { |x| ("emi".dup; x) * ("emi".dup; 2) }).first((Object.new; 3)))

p (puts "d"; [1, 2, 3].lazy).map { |x| x * 3 }.first(1)
p (puts "e"; (puts "f"; [1, 2, 3].lazy).map { |x| x * 3 }).first(1)
p (puts "c"; (puts "g"; [1, 2, 3].lazy)).map { |x| x * 3 }.first(1)
p (puts "h"; (nil; (puts "i"; [3, 1, 2].lazy)).select(&:odd?)).map { |x| x * 10 }.first(2)
q = (1..Float::INFINITY)
p (q.size; q.lazy).map { |x| x * x }.reject(&:even?).first(3)
e = [4, 5].each
p (e.size; e.lazy).map { |x| x + 1 }.to_a

# a call on a nested sequence ending in a constant
p (puts 1; (puts 2; (puts 3; Math))).sqrt((puts 4; 9.0))
D = (puts 5; (puts 6; Data)).define(:a)
p (puts 7; (puts 8; D)).new(1).a
