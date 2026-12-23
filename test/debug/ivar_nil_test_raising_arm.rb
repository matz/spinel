# Built with -g: the nil test a debug build puts ahead of a call on an ivar
# kept the arm it guards from reading as one that only raises. A computed
# instance_variable_set lets @h hold a Proxy while its type is open, so
# @h.length is split into a method_missing arm and the Hash's own; on a Hash
# the first is a bare raise, an sp_RbVal in C beside the other's sp_int.
class Proxy
  def method_missing(name, *args)
    name
  end
end

class Counter
  def initialize
    @h = {}
  end

  def add(k)
    @h[k] = true
    n = @h.length
    n
  end
end

c = Counter.new
puts c.add("a")
puts c.add(Proxy.new.foo)
Object.new.instance_variable_set("@" + "x", 1)

# the nil test itself still answers, ahead of the call
begin
  Counter.allocate.add("a")
rescue NoMethodError => e
  puts e.message
end
