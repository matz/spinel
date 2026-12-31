class Hidden
  private :hash
  def inside = [hash.class, self.hash == hash]
  alias saved hash
  public :saved
end
h = Hidden.new
p({h => 1}[h])
p h.inside, h.respond_to?(:hash), h.saved == h.send(:hash)
begin
  h.hash
rescue NoMethodError => e
  p e.name
end
class Hidden
  public :hash
end
p h.hash == h.saved, h.respond_to?(:hash)
class Hidden
  def hash = :override
end
p h.hash, h.saved.class, h.saved == Kernel.instance_method(:hash).bind_call(h)

# an alias of to_h made after a visibility change keeps the to_h of that time
Row = Data.define(:x) do
  def each = yield([:from, :enum])
  public :to_h
  alias member_hash to_h
  include Enumerable
end
p Row.new(1).member_hash

Late = Data.define(:x) do
  def each = yield([:from, :enum])
  include Enumerable
  public :to_h
  alias enum_hash to_h
end
p Late.new(1).enum_hash

Between = Data.define(:x) do
  def each = yield([:from, :enum])
  public :to_h
  include Enumerable
  alias enum_hash to_h
end
p Between.new(1).enum_hash, Between.new(1).to_h
