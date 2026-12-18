require "socket"

module Local
  Addrinfo = 42
end

def put(owner)
  owner.const_set(:Addrinfo, 18)
end
p put(Local), Local::Addrinfo
p ::Addrinfo.ip("127.0.0.1").ip_address
