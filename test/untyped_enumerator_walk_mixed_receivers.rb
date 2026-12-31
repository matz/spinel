# a call whose block breaks, on an endless Enumerator or another value by turns: the program's own methods, a
# delegator's and a Lazy's keep their answers
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
def gen = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
require "delegate"
class Own
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class Named
  def each_slice(n) = "own #{n}"
  def sum = "sum"
end
class Bag < Array
  def sort_by = "bag"
end
[gen, Own.new, Named.new, Bag[3, 1], SimpleDelegator.new([6, 7]), { a: 1 }, nil, 5, [1, 2].lazy].each_with_index do |e, i|
  t("#{i} slice") { e.each_slice(2) { |x| break x } }
  t("#{i} cons") { e.each_cons(2) { |x| break x } }
  t("#{i} sum") { e.sum { |x| break x } }
  t("#{i} sort_by") { e.sort_by { |x| break x } }
  t("#{i} zip") { e.zip([1]) { |x| break x } } unless i == 4
  t("#{i} uniq") { e.uniq { |x| break x } }
end
