# zip of a Range, and with a block of a Hash and an Enumerator
def t; p yield; rescue TypeError, ArgumentError => e; puts "#{e.class}: #{e.message}"; end

t { (1..4).zip([7, 8]) }
t { (1...4).zip(1..2, "x".."z") }
t { (1..3).zip }
t { (3..1).zip([1]) }
t { ("a".."c").zip(1..) }
t { (1..2).zip({ a: 1 }, [4, 5].each) }
t { (1..3).zip(3) }
seen = []
t { (1..3).zip([5]) { |pair| seen << pair } }
t { ("a".."b").zip([5, 6]) { |a, b| seen << "#{a}#{b}" } }
t { { a: 1, b: 2 }.zip([5]) { |pair| seen << pair } }
t { [8, 9].each.zip([5]) { |a, b| seen << [b, a] } }
p seen
t { (1..5).zip(1..5) { |a, _| break a * 10 if a == 3 } }
first = 7
t { (first..first + 2).zip(["a\n", "b\n"]).to_h }
class Range; def pairs = zip(self); end
t { (1..2).pairs }
