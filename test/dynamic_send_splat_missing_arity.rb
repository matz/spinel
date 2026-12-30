class Base
  def key(a, k: 0) = [:key, a, k]
end
class Many; end
class Miss
  def method_missing(n, *a, &b) = [n, a, b&.call]
end
def splat(r, m, *a) = r.__send__(m, *a)
def blk(r, m, *a, &b) = r.__send__(m, *a, &b)
[Base.new, Many.new, Miss.new, { foo: 5 }].each do |o|
  [[], [5], [5, 6], [5, 6, 7]].each do |a|
    begin
      p splat(o, :key, *a)
    rescue ArgumentError, NoMethodError => e
      p e.class, e.message
    end
    begin
      p blk(o, :key, *a) { 3 }
    rescue ArgumentError, NoMethodError => e
      p e.class, e.message
    end
  end
end
