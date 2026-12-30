# The copy of an Enumerator::Yielder is tied to no generator: a step through it raises.
def t; p yield; rescue => e; puts "#{e.class}: #{e.message}"; end
e = Enumerator.new do |y|
  t { y.dup << 1 }
  t { y.clone << 1 }
  t { y.dup.yield(1) }
  t { y.dup.call(1) }
  t { y.dup.to_proc.call(1) }
  t { y.freeze << 5; 0 }
  t { y.dup.class }
  t { y.dup.equal?(y) }
  t { y.dup.inspect.sub(/0x\h+/, "") }
  t { y.itself.equal?(y) }
  z = y.dup
  t { z << 3 }
  y << 2
end
p e.next, e.next
x = [Enumerator.new { |y| y.dup << 1 }]
t { x[0].to_a }
t { Enumerator.new { |y| y.dup << 1 }.first }
