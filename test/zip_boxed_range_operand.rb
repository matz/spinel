# A Range (or an Enumerator) whose class is known only as the program runs, a
# method's answer or an element of a mixed Array, gives zip its members, as
# many as the receiver has.
def range_or_list(n) = n > 0 ? (1..3) : [4]
def list_or_number(n) = n > 0 ? [7, 8] : 5

def try
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

p [7, 8].zip(range_or_list(1))
p [7, 8].zip(range_or_list(0))
p list_or_number(1).zip(range_or_list(1))
p (4..6).zip(range_or_list(1))
p({ a: 1 }.zip(range_or_list(1)))
p range_or_list(1).zip(range_or_list(1), range_or_list(0))
p [[7, 8], [9]].map { |row| row.zip(range_or_list(1)) }

shorter = [(1...3), nil][0]
p [7, 8, 9].zip(shorter)
empty = [(3..1), nil][0]
p [7, 8].zip(empty)
endless = [(1..), nil][0]
p [7, 8].zip(endless)
p list_or_number(1).zip(endless, [1])
[7, 8].zip(endless) { |a, b| p a + b }

forever = [Enumerator.new { |y| n = 0; loop { y << (n += 1) } }, nil][0]
p [7, 8].zip(forever)
p list_or_number(1).zip(forever, forever)
p [7, 8].zip(*[forever, endless])

beginless = [(..3), nil][0]
try { [7, 8].zip(beginless) }
floats = [(1.0..3), nil][0]
try { [7, 8].zip(floats) }
