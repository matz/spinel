require "socket"

module Other
  Local__Addrinfo = 15
end

class Factory
  def new(i) = i
end

module Local
  Addrinfo = Factory.new
  p Addrinfo.new(7)
end

p ::Addrinfo.ip("127.0.0.1").ip_address
p Local::Addrinfo.new(8)
p Addrinfo.ip("127.0.0.2").ip_address
p Other::Local__Addrinfo

def get(owner, key)
  owner.const_get(key)
end
p get(Local, :Addrinfo).new(9)
