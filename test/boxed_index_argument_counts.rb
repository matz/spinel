# `[]` and `[]=` with none, two or three arguments on a value of any class: the
# count a class does not take is an ArgumentError, a class with no such method
# a NoMethodError. A store of two keys used to leave the value as it was.
S = Struct.new(:q)
D = Data.define(:q)
class Below < Struct.new(:a); end
class Plain; end
def try
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

NONE = [S.new(1), Below.new(2), D.new(q: 1), Plain.new, 5, 2**70, 1.5, nil, true, :sym, 1..2, 1r,
        "ab".match(/a/), Time.at(0), /a/, $stdout, Thread.current, Random.new(1), [1].each, {1 => 2}, {a: 1}]
HOLD = [[1, 2, 3], ["a", "b"], [1.5, 2.5], [:a, 1], +"str"]

(NONE + HOLD).each { |x| try { p x[] } }
NONE.each { |x| try { p x[0, 1] } unless x.is_a?(Integer) }
HOLD.each { |x| p x[0, 1] }

NONE.each { |x| try { x[0, 1] = "z"; puts "stored" } }
i = 0
NONE.each { |x| try { x[i, "a".size] = x; puts "stored" } }
NONE.each { |x| try { x[0, 1], y = "z", 2; puts "stored #{y}" } }
NONE.each { |x| try { x[0..1] = "z"; puts "stored" } unless x.is_a?(Hash) }
HOLD.each { |x| x[0, 1] = x[1, 1]; p x }

rows = [[1, 2], nil, S.new(3)]
3.times { |r| try { rows[r][0, 1] = [7, 8]; p rows[r] } }
