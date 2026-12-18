require "socket"

def owner(fail)
  p :receiver
  raise "receiver" if fail
  Object
end

p owner(false).const_get("::Addrinfo")
p owner(false).const_get(:Addrinfo)
begin
  p owner(true).const_get("::Addrinfo")
rescue RuntimeError => e
  p e.message
end
