# include? and === defined in Range, on a Range of Times or of Dates, and a name
# CRuby lacks on a Range of Dates.
require "date"

module Within
  def include?(v) = v.is_a?(::Range) ? cover?(v) : super
  def ===(v) = v.is_a?(::Range) ? cover?(v) : super
end
Range.prepend(Within)

class Range
  def meets?(o) = cover?(o.begin) || o.cover?(self.begin)
end

def t(name)
  print name, " "
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

S = Time.utc(2024, 1, 1)
N = Time.utc(2024, 2, 1)
E = Time.utc(2024, 3, 1)
L = Time.utc(2025, 1, 1)
A = Date.new(2024, 1, 1)
M = Date.new(2024, 2, 1)
B = Date.new(2024, 3, 1)
Z = Date.new(2025, 1, 1)

t(:time_val) { [(S..E).include?(N), (S..E).include?(L), (S..E) === N, (S...E).include?(E), (S..E).member?(N)] }
t(:time_range) { [(S..E).include?(S..N), (S..E).include?(S..L), (S..E) === (S..N), (S..E).include?(S...E)] }
t(:time_open) { [(S..).include?(E..), (..E) === (..S), (S..).include?(N), (..E) === L] }
t(:time_other) { (S..E).include?(1) }
t(:date_val) { [(A..B).include?(M), (A..B).include?(Z), (A..B) === M, (A...B).include?(B), (A..B).member?(M)] }
t(:date_range) { [(A..B).include?(A..M), (A..B).include?(A..Z), (A..B) === (A..M), (A..B).include?(A...B)] }
t(:date_open) { (A..).include?(M) }
t(:meets) { [(A..M).meets?(M..B), (A..M).meets?(B..Z)] }
t(:others) { [(1..5).include?(2..3), ("a".."d").include?("b".."c"), (1.0..5.0).include?(2.0..3.0)] }
x = [S..E, A..B, 1..5]
t(:mixed) { x.map { |r| r.include?(r) } }
def q(r, v) = r.include?(v)
t(:param) { [q(S..E, S..N), q(A..B, A..M), q(1..5, 2..3)] }
t(:send) { [(S..E).send(:include?, S..N), (A..B).send(:include?, A..M)] }

# a method of the program's Range walks its objects from self
class Version
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o.is_a?(Version) ? @n <=> o.n : nil
  def succ = Version.new(@n + 1)
  def inspect = "v#{@n}"
end

class Range
  def listed = to_a
  def walked = [count, first(2), map(&:n), sum(0) { _1.n }, max(2), select { _1.n > 3 }, entries, frozen?]
  def printed = each { print _1.n }
  def counted = count
  def lazily = lazy.first(2)
  def least = min(2)
  def width = size
end

v = Version.new(1)..Version.new(5)
t(:listed) { v.listed }
t(:walked) { v.walked }
t(:printed) { v.printed; puts; nil }
t(:open) { [(nil..Version.new(5)).counted, (Version.new(5)..).counted] }
t(:open_date) { [(DateTime.new(2024, 1, 1)..).lazily.map(&:to_s), (DateTime.new(2024, 1, 1)..).least.map(&:to_s)] }
t(:width) { [v.width, ("a".."c").width, (1..3).width] }
t(:frozen) { [(DateTime.new(2024, 1, 1)..).frozen?, v.frozen?] }

# a beginless Range of objects, asked from self
class Range
  def final = last
  def low = min
  def lows = min(2)
  def low_by = min { _1 <=> _2 }
  def both = minmax
end

u = (..Version.new(5))
t(:final) { u.final }
rescue_range = ->(n, m) do
  print n, " "
  p u.send(m)
rescue RangeError => e
  puts "#{e.class}: #{e.message}"
end
rescue_range.call(:low, :low)
rescue_range.call(:lows, :lows)
rescue_range.call(:low_by, :low_by)
rescue_range.call(:both, :both)
begin
  (Version.new(5)..).low_by
rescue RangeError => e
  puts "#{e.class}: #{e.message}"
end
