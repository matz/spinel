# Enumerable#to_h with a block checks each answer as the walk takes it: a
# bad pair raises before the block runs on the later elements.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
end
def b(x) = [x, 1][0]
def t(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue StandardError => e
  puts "#{lab} #{e.class}: #{e.message}"
end
t("raise") { Coll.new(1, 2).to_h { |x| raise "boom #{x}" if x == 2; x } }
t("len") { Coll.new(1, 2).to_h { |x| raise "boom #{x}" if x == 2; [x] } }
t("ok") { Coll.new(1, 2).to_h { |x| [x, x * 2] } }
t("brk") { Coll.new(1, 2).to_h { |x| break :b if x == 2; x } }
t("thr") { catch(:t) { Coll.new(1, 2).to_h { |x| throw :t, 7 if x == 2; x } } }
t("B raise") { b(Coll.new(1, 2)).to_h { |x| raise "boom #{x}" if x == 2; x } }
t("B ok") { b(Coll.new(1, 2)).to_h { |x| [x, x * 2] } }
t("str") { Coll.new("a", "b").to_h { |x| [x, x.upcase] } }
class Pairs
  include Enumerable
  def each
    yield 1, :a
    yield 2, :b
  end
end
t("pairs") { Pairs.new.to_h { |x, y| raise "boom" if x == 2; [y, x] } }
t("pairs ok") { Pairs.new.to_h { |x, y| [y, x] } }
