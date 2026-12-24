# zip with a block on a receiver only known at run time: an object whose
# class includes Enumerable walks the elements its #each yields, a Hash
# its pairs, a Range its members; one with no #each is NoMethodError.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
end
class Bare; end
def b(x) = [x, 1][0]
def t(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue StandardError => e
  puts "#{lab} #{e.class}: #{e.message}"
end
rows = []
t("coll") { b(Coll.new(3, 1, 2)).zip([0, 0, 0]) { |x, y| rows << [x, y] } }
t("coll rest") { b(Coll.new(3, 1)).zip([7]) { |x, *r| rows << [x, r] } }
t("break") { b(Coll.new(3, 1, 2)).zip([0]) { |x, *| break [:brk, x] if x == 1 } }
t("hash") { b({ a: 1 }).zip([5]) { |x, y| rows << [x, y] } }
t("range") { b(1..2).zip([5, 6]) { |x, y| rows << [x, y] } }
t("bare") { b(Bare.new).zip([1]) { |x, y| rows << x } }
p rows
