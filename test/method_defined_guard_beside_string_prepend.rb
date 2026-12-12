# A `method_defined?` guard in a class body is answered at compile time
# beside a String's own prepend, insert or concat called in some method:
# `@s.prepend(v.to_s)` takes a String, so it mixes no module into any
# class, where every call named prepend counted as one that might and the
# guarded alias was refused.
class Buf
  def initialize = @s = +""
  def prepend(v)
    @s.prepend(v.to_s)
    self
  end
  def wrap(a, b)
    @s.prepend("[#{a}]")
    @s.prepend("<", ">")
    @s.concat(b.to_str)
    self
  end
  def to_s = @s
end
class HWIA < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)
  alias_method :regular_update, :update unless method_defined?(:regular_update)
  def []=(key, value)
    regular_writer(key.to_s, value)
  end
  def merge_raw(other) = regular_update(other)
  def update(other)
    other.each { |k, v| self[k] = v }
    self
  end
end
h = HWIA.new
h[:a] = 1
h.update(b: 2)
h.merge_raw("c" => 3)
p h
p Buf.new.prepend("x").to_s
p Buf.new.wrap(1, "z").to_s
p HWIA.method_defined?(:regular_writer)
