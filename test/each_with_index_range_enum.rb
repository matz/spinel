# each_with_index with no block on a long Integer Range pairs the values as
# they are pulled (listing them ran out of memory), and on a Float Range raises
# only once it is walked (it answered []).
def report(e)
  p e
  p e.size
  p e.first(2)
  p e.next, e.next
rescue TypeError => x
  puts "TypeError: #{x.message}"
end

def walk(e)
  p e
  p e.to_a
rescue TypeError => x
  puts "TypeError: #{x.message}"
end

VALUES = [1..300_000_000, 1...300_000_000, 1..3, [3, 4]]
VALUES.each { |v| report(v.each_with_index) }
FLOATS = [1.0..2.0, [3, 4]]
FLOATS.each { |v| walk(v.each_with_index) }
