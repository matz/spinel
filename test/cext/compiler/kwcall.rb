require_relative "kwcall"
class Taker
  def take(*args, **keys) = [args, keys]
end
class Named
  private def take(x, k: 0) = [x, k]
end
p KeyCall.invoke(Taker.new, 1, {k: 2}, true)
p KeyCall.invoke(Taker.new, 1, {k: 2}, false)
p KeyCall.invoke(Named.new, 1, {k: 2}, true)
begin
  p KeyCall.invoke(Named.new, 1, {k: 2}, false)
rescue ArgumentError => e
  p e.class
end
p KeyCall.forward(Taker.new, :take, 1, 2, {k: 3})
p KeyCall.forward(Taker.new, :take)
p KeyCall.forward(Taker.new, :take, {})
p KeyCall.forward([1, 2], :length)
p KeyCall.forward("a-b-c", :split, "-", {})

args = [1, {k: 5}]
p KeyCall.call_proc(proc { |a, k: 0| [a, k] }, args, true)
p KeyCall.call_proc(->(a, k:) { [a, k] }, args, true)
p KeyCall.call_proc(proc { |*values| values }, args, false)
p args
