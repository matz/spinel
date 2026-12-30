# `block_given? and yield x` ends a method that no call gives a block and a
# computed send can reach: the missing block's value takes the operator's type
module Loop
  class Connection
    def reconnect(server, port)
      Loop.reconnect server, port, self
    end
    def label = "connection"
  end
  def self.callback(object = nil, method = nil, &blk)
    if object && method
      lambda { |*args| object.__send__ method, *args }
    else
      blk
    end
  end
  def self.reconnect(server, port, handler)
    puts "#{server}:#{port} #{handler.label}"
    block_given? and yield handler
  end
  def self.first_of(server, handler)
    server == "" || (block_given? && yield(handler))
  end
end

p Loop.callback(Loop::Connection.new, :reconnect).call("host", 80)
p Loop::Connection.new.reconnect("other", 81)
p Loop.first_of("", nil), Loop.first_of("a", nil)
p Loop.callback { |x| x * 2 }.call(21)

def choice(x)
  x || yield(7)
end
p choice(true)
begin
  choice(false)
rescue LocalJumpError => e
  puts e.message
end

def check
  yield || false
end
begin
  check
rescue LocalJumpError => e
  puts e.message
end
