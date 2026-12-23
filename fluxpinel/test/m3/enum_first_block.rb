# first and take with a block, which CRuby ignores: the walk ends after the elements asked for
def count
  return to_enum(:count) { 9 } unless block_given?
  9.times { |i| puts "yield #{i}"; yield i }
end
p count.first(2) { raise }, count.first { raise }, count.take(1) { raise }
class Few
  include Enumerable
  def each = 5.times { |i| puts "each #{i}"; yield i }
end
p Few.new.first(2) { raise }, Few.new.first { raise }, Few.new.take(1) { raise }
p({ a: 1 }.first { raise }, (1..3).first(2) { raise }, [1, 2].take(1) { raise })
