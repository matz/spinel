# A method that forwards `(*, &)`, `(*a, &b)` or a splat and a literal
# block to a Hash method on a value that can be a Hash or an object of a
# program class with the same methods: the Hash's method runs the block
# (each_pair, each_value, each_key, transform_values, fetch's default).
class LazyAttributeHash
  def transform_values(*, &) = materialize.transform_values(*, &)
  def each_value(*, &) = materialize.each_value(*, &)
  def each_pair(*, &) = materialize.each_pair(*, &)
  def fetch(*, &) = materialize.fetch(*, &)
  def except(*, &) = materialize.except(*, &)

  def initialize(values)
    @values = values
    @delegate_hash = {}
  end

  def [](key) = delegate_hash[key] || (delegate_hash[key] = values[key].to_s)

  protected
    def materialize
      values.each_key { |key| self[key] }
      delegate_hash
    end

  private
    attr_reader :values, :delegate_hash
end

class AttributeSet
  def initialize(attributes) = @attributes = attributes
  def each_value(*, &) = attributes.each_value(*, &)
  def fetch(*, &) = attributes.fetch(*, &)
  def except(*, &) = attributes.except(*, &)
  def to_h = attributes.transform_values { |v| v.upcase }
  attr_reader :attributes
end

lazy = LazyAttributeHash.new({ a: 1, b: 2 })
lazy.each_pair { |k, v| p [k, v] }
lazy.each_value { |v| p v }
p lazy.fetch(:a)
p lazy.fetch(:z) { "dflt" }
p lazy.except(:a)
set = AttributeSet.new(ARGV.size > 5 ? { a: "x" } : LazyAttributeHash.new({ a: 3 }))
set.each_value { |v| p v }
p set.to_h
set2 = AttributeSet.new({ q: "y" })
set2.each_value { |v| p v }

class W2
  def initialize(h) = @h = h
  def fetch(*, &) = @h.fetch(*, &)
  def each_key(*, &) = @h.each_key(*, &)
end
class S2
  def initialize(a) = @a = a
  def fetch(*, &) = @a.fetch(*, &)
  def each_key(*a, &b) = @a.each_key(*a, &b)
end
[S2.new(W2.new({ a: 1 })), S2.new({ b: 2 })].each do |s|
  p s.fetch(:a) { "dflt" }
  p s.fetch(:b, 0)
  s.each_key { |k| p k }
end
begin
  S2.new({ b: 2 }).each_key(1) { }
rescue ArgumentError => e
  p e.message
end
