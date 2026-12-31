# The methods of a Lazy held as a value that group, search and repeat, and those that read it from outside.
class M
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
  end
end
def hold(x) = x.lazy
l = hold(1..6)
m = hold(M.new)
p l.grep(2..3), l.grep(2..3).to_a, l.grep(2..3) { |x| x * 10 }.to_a, l.grep(2..3).size, l.grep(nil).to_a, l.grep(nil)
p l.grep_v(2..5).to_a, l.grep_v(2..5) { |x| x * 2 }.to_a, l.grep(Integer).grep(4..).map { |x| x + 1 }.first(2)
p m.grep(Array).to_a, m.grep(Array) { |x| x }.to_a, m.grep(Array) { |x, y| [y, x] }.to_a, m.grep(Array).map { |x, y| [y, x] }.to_a
p hold(1..).grep(->(x) { x % 3 == 0 }).first(3), hold(["ab", "c"]).grep(/a(.)/).to_a
p l.chunk { |x| x.even? }.first(2), l.chunk { |x| x < 4 }.to_a, l.chunk { |x| x }.size
p l.chunk { |x| x < 3 ? :_alone : x == 4 ? nil : x == 6 ? :_separator : 1 }.to_a
begin
  l.chunk { :_x }.to_a
rescue RuntimeError => e
  p e.message
end
p m.chunk { |x| x.class }.to_a, hold(1..).chunk { |x| x / 3 }.map { |k, v| [k, v.sum] }.first(3)
p l.slice_before { |x| x.even? }.to_a, l.slice_before(3).to_a, l.slice_after(3).to_a, l.slice_after(&:even?).first(1), hold([]).slice_before(1).to_a
n = []
l.slice_before { |x| n << x; false }.to_a
p n
[-> { l.slice_before }, -> { l.slice_after }, -> { l.slice_before(1) { } }, -> { l.slice_after(1) { } }, -> { l.slice_before(1, 2) }, -> { l.cycle(1, 2) }, -> { l.cycle("a").to_a }].each do |f|
  f.call
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
