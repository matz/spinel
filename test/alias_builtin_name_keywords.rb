# methods the program aliases to the name of a builtin with an optional
# argument or keywords of its own, called with keywords
module Pk
  def load(src, options = nil)
    [src, options]
  end
  def dump(v, io = nil, **opts)
    [v, io, opts]
  end
  def kw(src, offset: 0, symbolize_keys: false) = [src, offset, symbolize_keys]
  module_function :load, :dump, :kw
  class << self
    alias unpack load
    alias pack dump
    alias unpack1 kw
  end
end
class Conv
  def take(a, opts = {}) = [a, opts]
  def put(a, base: 10) = [a, base]
  alias unpack take
  alias_method :round, :put
  alias to_time put
end

p Pk.unpack("s", symbolize_keys: true)
p Pk.unpack("s", offset: 1)
p Pk.unpack("s", **{offset: 2})
p Pk.unpack("s", {"a" => 1})
p Pk.unpack("s")
p Pk.pack(1, buffer: "x"), Pk.pack(1, :io, buffer: "x"), Pk.pack(1)
p Pk.unpack1("s", offset: 3), Pk.unpack1("s", symbolize_keys: true)
c = Conv.new
p c.unpack(1, offset: 2), c.unpack(1, a: 1, b: 2), c.unpack(1)
p c.round(1, base: 3), c.round(1), c.to_time(1, base: 4)
p [1, 2].pack("C*", buffer: +"x").bytes, "abc".unpack("C*", offset: 1), "abc".unpack1("C", offset: 2)
p 15.round(half: :even), 2.5.round(half: :down)

class Reader
  def read(opts = {}) = opts
  alias_method :sample, :read
end
def grab(x, opts) = x.sample(**opts)
p grab(Reader.new, {count: 2})
p [1].sample(random: Random.new(1))
