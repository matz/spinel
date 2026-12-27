# A loop ended by a StopIteration raised inside a rescue clause leaves that
# clause: $! is again what it was before the loop. The clause's exception
# stayed in $!, became the cause of the next raise, and after 1024 such loops
# the program ended with "rescue nesting too deep".
def drain(source)
  loop do
    Integer("x")
  rescue ArgumentError
    source.next
  end
end

def drained(source)
  result = loop do
    Integer("x")
  rescue ArgumentError
    source.next
  end
  [result, $!]
end

drain([1, 2].each)
p $!
p drained([1, 2].each)

begin
  raise "next"
rescue => e
  p e.cause
end

begin
  raise "outer"
rescue
  drain([1].each)
  p $!
  p drained([1].each)
end
p $!

1100.times { drain([].each) }
1100.times { drained([].each) }
puts "still running"

# The search of an Enumerator opens the same frame. It answers nil where
# CRuby raises the block's StopIteration, so only $! is compared.
numbers = Enumerator.new { |y| y << 1 }
(numbers.find { Integer("x") rescue raise(StopIteration) }) rescue nil
p $!
