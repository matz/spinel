# Boxed receiver `#hash` dispatches to user-defined methods and readers
# (preserving non-Integer return values, optional parameters, blocks, and
# visibility checks) while falling back to the builtin key hash for other
# values.

class SymHash
  def hash = :sym_hash
end

class StrHash
  def hash = "str_hash"
end

class PrivHash
  private
  def hash = 42
end

class OptHash
  def hash(x = 7) = x
end

class ReaderHash
  attr_reader :hash
  def initialize(v) = @hash = v
end

class BlkHash
  def hash = yield
end

class PlainObj
end

def call_hash(o)
  o.hash
rescue => e
  [e.class, e.message.include?("private")]
end

[SymHash.new, StrHash.new, PrivHash.new, OptHash.new, ReaderHash.new(:rd), PlainObj.new, 1, "x"].each do |x|
  r = call_hash(x)
  p(r.is_a?(Integer) && (x.is_a?(PlainObj) || x.is_a?(Integer) || x.is_a?(String)) ? :builtin_int : r)
end

[BlkHash.new, 1].each do |x|
  r = x.hash { :from_block }
  p(r.is_a?(Integer) ? :builtin_int : r)
end
