# an arithmetic sequence's to_s is Object's, and its bare first is the begin as written
s = 1.step(10, 3)
puts s.to_s.start_with?("#<Enumerator::ArithmeticSequence:")
puts s.to_s == s.inspect
puts s.inspect
p 1.step(2.0, 0.5).first
p (1...1).step(3).first
p (1..10).step(3).first
p (3..1).step(1).first
p 1.0.step(2.0, 0.5).first
p (1.0..2.0).step(0.5).first
p (1..).step(2).first
p 5.step(1, -2).first
p (1..3).step(-1).first
p (1.0...1.0).step(1).first
p 1.step(2.0, 0.5).first(2)
p (1..10).step(3).first(2)
p [4, 5].each.first
p [].each.first
p (1..).each.first
puts "#{(1..10).step(3)}".start_with?("#<Enumerator::ArithmeticSequence:")
