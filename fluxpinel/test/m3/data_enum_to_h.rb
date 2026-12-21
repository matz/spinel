class Row < Data.define(:x)
  include Enumerable
  def each
    yield [:z, 9]
  end
  def bare = to_h
  def bare_blk = to_h { |k, v| [k, v + 1] }
  def explicit = self.to_h
  alias my_to_h to_h
end

r = Row.new(1)
p r.bare
p r.bare_blk
p r.explicit
p r.my_to_h

class RowSuper < Data.define(:x)
  include Enumerable
  def each
    yield [:q, 7]
  end
  def to_h = super
end
p RowSuper.new(1).to_h

class RowNoEach < Data.define(:x)
  include Enumerable
  def bare = to_h
end
begin
  p RowNoEach.new(1).bare
rescue NoMethodError => e
  p [e.class, e.name]
end
begin
  p RowNoEach.new(1).to_h
rescue NoMethodError => e
  p [e.class, e.name]
end

class PlainData < Data.define(:x)
  def bare = to_h
end
p PlainData.new(1).bare
