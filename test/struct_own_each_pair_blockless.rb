# A Struct's own each_pair runs when it is called without a block, and Struct's
# is there beside an each the program writes.
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue StandardError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
Fixed = Struct.new(:a) do
  def each_pair = 5
end
Guarded = Struct.new(:a, :b) do
  def each_pair
    return to_enum(:each_pair) { 7 } unless block_given?
    yield :only, a
  end
end
Handed = Struct.new(:a, :b) do
  def each_pair(&b)
    puts "pairs"
    super(&b)
  end
end
Yields = Struct.new(:a) do
  def each_pair = yield(a)
end
class Base < Struct.new(:a)
  def each_pair = [:base, a]
end
class Sub < Base; end
module M
  def each_pair = [:mixed, a]
end
class Mixed < Struct.new(:a)
  include M
end
class Pre < Struct.new(:a)
  prepend M
end
Plain = Struct.new(:a, :b)
class PlainSub < Plain; end
t("fixed") { Fixed.new(1).each_pair }
t("fixed block") { Fixed.new(1).each_pair { |x| p x } }
t("guarded") { Guarded.new(1, 2).each_pair.to_a }
t("guarded size") { Guarded.new(1, 2).each_pair.size }
t("yields") { Yields.new(1).each_pair }
t("sub") { Sub.new(1).each_pair }
t("mixed") { Mixed.new(1).each_pair }
t("prepend") { Pre.new(1).each_pair }
t("plain") { Plain.new(1, 2).each_pair.to_a }
t("plain next") { Plain.new(1, 2).each_pair.next }
t("plain size") { Plain.new(1, 2).each_pair.size }
t("plain sub") { PlainSub.new(1, 2).each_pair.to_a }
t("map") { Plain.new(1, 2).each_pair.map { |k, v| [v, k] } }
t("boxed") { [Fixed.new(1), Plain.new(1, 2), {q: 1}].map { |o| r = o.each_pair; r.is_a?(Integer) ? r : r.to_a } }
s = Fixed.new(1)
def s.each_pair = 9
t("singleton") { s.each_pair }
t("send") { Fixed.new(1).send(:each_pair) }
Own = Struct.new(:a, :b) do
  def each
    yield 10
    self
  end
end
Sup = Struct.new(:a, :b) do
  def each = super
end
o = Own.new(1, 2)
t("own each, each_pair") { o.each_pair { |k, v| p [k, v] }.equal?(o) }
t("own each, each_pair enum") { o.each_pair.to_a }
t("super each, each_pair") { Sup.new(1, 2).each_pair { |k, v| p [k, v] } }
class Read < Struct.new(:a)
  attr_reader :each_pair, :each_with_index
  def initialize(a)
    super
    @each_pair = :read
    @each_with_index = [a, :index]
  end
end
t("reader") { Read.new(1).each_pair }
t("reader each_with_index") { Read.new(1).each_with_index }
