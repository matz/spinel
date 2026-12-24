# `...` into String#encode from calls with different argument counts, as
# ActiveSupport::SafeBuffer forwards it
class Buffer < String
  def encode(...) = super
end
class Upper < String
  def encode(...) = to_str.encode(...)
end

def t
  p yield
rescue ArgumentError, EncodingError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

[Buffer, Upper].each do |k|
  b = k.new("a\u00e9")
  t { b.encode }
  t { b.encode("UTF-8") }
  t { b.encode("US-ASCII", "UTF-8") }
  t { b.encode("US-ASCII", invalid: :replace, undef: :replace) }
  t { b.encode("US-ASCII", "UTF-8", undef: :replace, replace: "?") }
  t { b.encode("UTF-8", "US-ASCII", 3) }
end
args = ["UTF-8"]
opts = { invalid: :replace }
t { Buffer.new("a").encode(*args, **opts) }
# encode keeps the subclass, as it does without the forward
[Buffer, Upper].each do |k|
  t { k.new("a").encode.class }
  t { k.new("a").encode("UTF-8", "US-ASCII").class }
  t { k.new("a").encode("US-ASCII", invalid: :replace).class }
end
