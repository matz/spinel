# Two method_missing forwarders handing on `&block` through a send of a
# name other than a literal, beside a library that forwards blocks in
# many methods (uri): whether each `&x` hands a Proc or nil walked every
# forwarder's callers over and over, and the compile took minutes.

require "uri"

class Fwd
  def initialize(target)
    @target = target
  end

  def method_missing(m, *args, &block)
    @target.__send__(m, *args, &block)
  end

  def respond_to_missing?(m, include_private = false)
    @target.respond_to?(m, include_private)
  end
end

class KwFwd
  def initialize(target)
    @target = target
  end

  def method_missing(m, *args, **kw, &block)
    @target.__send__(m, *args, **kw, &block)
  end

  def respond_to_missing?(m, include_private = false)
    @target.respond_to?(m, include_private)
  end
end

u = URI("http://example.com/a/b?x=1")
p Fwd.new(u).host
p KwFwd.new(u).path
p Fwd.new([1, 2, 3]).map { |x| x * 2 }
p KwFwd.new([1, 2, 3]).sum { |x| x + 1 }
