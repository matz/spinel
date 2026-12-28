# A class over a builtin (or a plain class) whose method calls a name the
# builtin answers, where a class below it has its own method of the name: the
# object's class picks, as between any two classes of the program.
require "stringio"

class Row < Array
  def ask_size = size
  def ask_first = first
  def ask_self_first = self.first
  def ask_at(i) = self[i]
  def ask_map = map { |x| x + 1 }
  def ask_find = find_all { |x| x > 1 }
  def ask_each
    each { |x| p x }
  end
  def ask_slices = each_slice(2) { |a| p a }
  def ask_to_h = to_h { |x| [x, 1] }
  def put(i, v) = (self[i] = v)
  def add(i) = (self[i] += 10)
  def fill_in(i) = (self[i] ||= 5)
  def two
    self[0], x = 7, 8
    x
  end
end
class Below < Row
  def size = 99
  def first = :mine
  def [](i) = [:at, super]
  def map = [:map, yield(5)]
  def find_all = :found
  def each = yield(:only)
  def each_slice(n) = yield([n])
  def to_h = [:h, yield(3)]
end
class Store < Row
  def []=(k, v)
    p [:set, k, v]
    super(k, v * 2)
  end
end
[Row.new([1, 2]), Below.new([1, 2])].each do |o|
  p o.ask_size, o.ask_first, o.ask_self_first, o.ask_at(1), o.ask_map, o.ask_find
  o.ask_each
  o.ask_slices
  p o.ask_to_h
end
[Row.new([1, 2]), Store.new([1, 2])].each do |o|
  p o.put(0, 3), o.add(1), o.fill_in(3), o.two, o.to_a
  o[1], y = 3, 4
  p o.to_a, y
end

class Table < Hash
  def ask = fetch(:a) { :none }
  def ask_key = key?(:zz)
  def keep(k, v)
    store(k, v)
    1
  end
  def add(k) = (self[k] += 1)
  def pairs = each_pair { |k, v| p [k, v] }
end
class Own < Table
  def fetch(k) = [:own, k]
  def key?(k) = true
  def store(k, v) = p([:store, k, v])
  def [](k) = 40
  def each_pair = yield(:x, :y)
end
[Table.new, Own.new].each do |o|
  o[:a] = 1
  p o.ask, o.ask_key, o.keep(:b, 2), o.add(:a)
  o.pairs
end

class Text < String
  def ask = upcase
  def ask_len = length
  def ask_gsub = gsub(/a/) { |x| x * 2 }
  def ask_chars
    each_char { |ch| p ch }
    nil
  end
end
class Loud < Text
  def upcase = "loud"
  def length = -1
  def gsub(*) = "none"
  def each_char = yield("?")
end
[Text.new("ab"), Loud.new("ab")].each do |o|
  p o.ask, o.ask_len, o.ask_gsub
  o.ask_chars
end

class Span < Range
  def ask = [first, sum, cover?(2)]
end
class Fixed < Span
  def first = :first
  def sum = :sum
  def cover?(x) = :cover
end
p Span.new(1, 3).ask, Fixed.new(1, 3).ask

class Failure < StandardError
  def ask = "<#{message}>"
end
class Quiet < Failure
  def message = "quiet"
end
p Failure.new("loud").ask, Quiet.new("loud").ask

class Out < StringIO
  def ask = read
end
class Fake < Out
  def read = "fake"
end
p Out.new("text").ask, Fake.new("text").ask

class Num < Numeric
  def ask = [zero?, integer?]
  def zero? = false
end
class Whole < Num
  def integer? = true
end
p Num.new.ask, Whole.new.ask

class Plain
  def ask = [frozen?, respond_to?(:nothing), itself.equal?(self)]
  def ask_tap = tap { |x| p x.class }.class
end
class Odd < Plain
  def frozen? = :odd
  def respond_to?(*) = :any
  def tap = 3
end
p Plain.new.ask, Plain.new.ask_tap, Odd.new.ask, Odd.new.ask_tap
