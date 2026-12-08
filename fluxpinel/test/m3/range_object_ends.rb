# A Range whose ends are objects of the program: the ends compare with
# their own <=>, and the Range walks with their succ.

def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class} #{e.message}"
end

# an end that compares, walks (succ) and converts to an Integer
class Idx
  include Comparable
  attr_reader :n

  def initialize(n) = @n = n
  def <=>(other) = other.is_a?(Idx) ? @n <=> other.n : nil
  def succ = Idx.new(@n + 1)
  def to_int = @n
  def inspect = "#<Idx #{@n}>"
  def to_s = "i#{@n}"
  def hash = @n.hash
  def eql?(other) = other.is_a?(Idx) && @n == other.n
end

# an end that compares and does not walk
class Ver
  include Comparable
  attr_reader :parts

  def initialize(text) = @parts = text.split(".").map(&:to_i)
  def <=>(other) = other.is_a?(Ver) ? @parts <=> other.parts : nil
  def inspect = "#<Ver #{@parts.join('.')}>"
end

def i(n) = Idx.new(n)

r = i(1)..i(4)
x = i(1)...i(4)
t("class") { [r.class, r.is_a?(Range), Range === r, r.is_a?(Enumerable)] }
t("ends") { [r.begin, r.end, r.first, r.last, r.min, r.max, x.max] }
t("exclude_end?") { [r.exclude_end?, x.exclude_end?] }
t("inspect") { [r.inspect, x.inspect, r.to_s, x.to_s] }
t("==") { [r == (i(1)..i(4)), r == x, r == (i(1)..i(5)), r == 5, r.eql?(i(1)..i(4)), r.hash == (i(1)..i(4)).hash] }
t("dup") { [r.dup == r, r.frozen?, r.dup.frozen?, r.clone.frozen?] }
t("cover?") { [r.cover?(i(1)), r.cover?(i(4)), x.cover?(i(4)), r.cover?(i(5)), r.cover?(i(0)), r.cover?(3), r.cover?(nil)] }
t("===") { [r === i(3), r === i(9), x === i(4)] }
t("case") do
  [i(2), i(7)].map do |v|
    case v
    when r then :in
    else :out
    end
  end
end
t("include?") { [r.include?(i(3)), r.include?(i(4)), x.include?(i(4)), r.member?(i(9))] }
t("to_a") { [r.to_a, x.to_a, r.entries] }
t("each") do
  seen = []
  back = r.each { |v| seen << v.n }
  [seen, back.equal?(r)]
end
t("each with no block") { [r.each.class, r.each.next, r.each.to_a.size] }
t("break") { r.each { |v| break v.n * 10 if v.n == 3 } }
t("map") { [r.map(&:n), x.map { |v| v.n * 2 }, r.select { |v| v.n.even? }, r.reject { |v| v.n.even? }] }
t("with_index") { [r.each_with_index.to_a, r.each_slice(2).to_a, r.each_cons(3).to_a.size] }
t("first and last") { [r.first(2), r.last(2), x.last(2), r.first(0), r.take(1), r.drop(3)] }
t("count") { [r.count, x.count, r.count { |v| v.n > 2 }, r.to_a.size] }
t("find") { [r.find { |v| v.n > 2 }, r.find_index(i(3)), r.any? { |v| v.n > 3 }, r.all? { |v| v.n > 0 }, r.none?] }
t("min and max with a block") { [r.min { |a, b| b <=> a }, r.max { |a, b| b <=> a }, r.minmax, r.min_by { |v| -v.n }] }
t("reduce") { [r.reduce(0) { |sum, v| sum + v.n }, r.sum(&:n), r.inject { |a, b| a.n > b.n ? a : b }] }
t("sort") { [r.sort.first, r.sort_by { |v| -v.n }.first, r.to_a.reverse.first, r.reverse_each.to_a.first] }
t("zip") { [r.zip(r.to_a).first, r.each_with_object([]) { |v, acc| acc << v.n }, r.group_by { |v| v.n.odd? }.keys] }
t("size") { [r.size, x.size] }
t("step") { [r.step(2).to_a, r.step(3).map(&:n)] }
t("%") { (r % 2).to_a }
t("empty") { [(i(4)..i(1)).to_a, (i(2)...i(2)).to_a, (i(2)..i(2)).to_a, (i(4)..i(1)).min, (i(4)..i(1)).cover?(i(2))] }

# a String method takes the ends by to_int
t("byteslice") { ["hello!".byteslice(i(1)..i(3)), "hello!".byteslice(i(1)...i(3)), "hello!"[i(2)..i(4)]] }
t("Array#[]") { [[10, 20, 30, 40, 50][i(1)..i(2)], [10, 20, 30][i(1)..]] }

# ends that compare and do not walk
v = Ver.new("1.2")..Ver.new("2.0")
t("no succ: the ends") { [v.class, v.begin, v.max, v.inspect] }
t("no succ: cover?") { [v.cover?(Ver.new("1.10")), v === Ver.new("2.1"), v.cover?(Ver.new("1.2"))] }
t("no succ: each") { v.each { |e| e } }
t("no succ: to_a") { v.to_a }
t("no succ: include?") { v.include?(Ver.new("1.5")) }
t("no succ: size") { v.size }
t("no succ: first") { [v.first, v.min, v.last] }
t("no succ: first(n)") { v.first(1) }

# ends that do not compare with each other
t("bad value") { i(1)..5 }
t("bad value: Range.new") { Range.new(i(1), Ver.new("1")) }
t("bad value: no <=>") { Object.new..Object.new }
t("Range.new") { [Range.new(i(1), i(2)), Range.new(i(1), i(2), true), Range.new(i(1), i(3), true).to_a] }

# a Range with one end
e = (i(2)..)
b = (..i(3))
t("endless") { [e.inspect, e.end, e.cover?(i(99)), e.cover?(i(1)), e.first(2), e === i(5), e.size] }
t("endless: each") { e.each { |q| break q.n if q.n > 4 } }
t("endless: to_a") { e.to_a }
t("beginless") { [b.inspect, b.begin, b.cover?(i(-5)), b.cover?(i(4)), b === i(3), (...i(3)) === i(3)] }
t("beginless: each") { b.each { |q| q } }
t("beginless: to_a") { b.to_a }
t("beginless: first") { b.first }
