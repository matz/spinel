class Items
  def each(n = 2)
    n.times { |i| yield i }
  end

  private :to_enum, :enum_for
  def inside
    e = to_enum(:each, 3) { 3 }
    p e.size, e.to_a, enum_for.to_a
  end
end
items = Items.new
items.inside
p items.respond_to?(:to_enum)
class Items
  public :to_enum, :enum_for
end
p items.to_enum.to_a, items.enum_for(:each, 1).to_a

class Wrapped
  def each(n = 2) = n.times { |i| yield i }
  def to_enum(*) = super
  def enum_for(*) = super
end
p Wrapped.new.to_enum(:each, 3).to_a, Wrapped.new.enum_for.to_a
