# Addrinfo#listen answers a Socket also where the method that calls it is run
# by a name the compiler does not see, or where the receiver is a constant that
# named a class before: accept, accept_nonblock and sysaccept answer an Array.
require "socket"

# (no method here is called by its name: one that is would widen the answer
# for the whole program)
class Factory
  def by_send; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_public_send; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_underscored; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_public_method; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_method_name; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_computed; Addrinfo.tcp("127.0.0.1", 0).listen; end
  define_method(:by_define) { Addrinfo.tcp("127.0.0.1", 0).listen }
  def by_thread; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_two_hops; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def hop = by_two_hops
  def by_default(server = Addrinfo.tcp("127.0.0.1", 0).listen) = server
  def by_super; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def by_at_exit; Addrinfo.tcp("127.0.0.1", 0).listen; end
  def self.by_module; Addrinfo.tcp("127.0.0.1", 0).listen; end
end

class Sub < Factory
  def by_super = super
end

def kinds(server)
  port = server.local_address.ip_port
  first = TCPSocket.new("127.0.0.1", port)
  a = server.accept
  second = TCPSocket.new("127.0.0.1", port)
  server.wait_readable
  b = server.accept_nonblock
  third = TCPSocket.new("127.0.0.1", port)
  server.wait_readable
  d = server.sysaccept
  p [a.class, b.class, d.class]
  [a[0], b[0], first, second, third, server].each(&:close)
end

kinds(Factory.new.send(:by_send))
kinds(Factory.new.public_send(:by_public_send))
kinds(Factory.new.__send__("by_underscored"))
kinds(Factory.new.public_method(:by_public_method).call)
kinds([:by_method_name].map { |name| Factory.new.method(name).call }.first)
kinds(Factory.new.send("by_" + "computed"))
kinds(Factory.new.send(:by_define))
kinds(Thread.new { Factory.new.send(:by_thread) }.value)
kinds(Factory.new.send(:hop))
kinds(Factory.new.send(:by_default))
kinds(Sub.new.send(:by_super))
kinds(Factory.send(:by_module))

class Later; end
Later = Addrinfo.tcp("127.0.0.1", 0)
kinds(Later.listen)

at_exit { kinds(Factory.new.send(:by_at_exit)) }
