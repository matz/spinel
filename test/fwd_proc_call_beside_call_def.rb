# `pr.call(...)` in a `...` forwarder, in a program that also defines a
# `call` method of its own (json's package does), passes the caller's
# keywords and block to the proc.

class Value
  attr_reader :limit, :name
  def initialize(name = nil, limit: nil)
    @name = name
    @limit = limit
  end
end

class Handler
  def call(v) = "handled #{v}"
end

def lookup(pr, ...)
  pr.call(...)
end

pr = proc { |*args, **kwargs| Value.new(*args, **kwargs) }
p lookup(pr, limit: 5).limit
v = lookup(pr, :str, limit: 7)
p v.name, v.limit
p lookup(pr).limit
p lookup(Handler.new, 3)
blk = proc { |a, &b| b.call(a) }
p lookup(blk, 4) { |x| x * 10 }
