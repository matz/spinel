require "socket"
module Local
  Addrinfo = 42
end
class Bare < BasicObject; end
class Other; end
def fetch(owner)
  owner.const_get(:Addrinfo)
rescue NameError => e
  e.message
end
p fetch(Local)
p fetch(Bare)
p fetch(Other)
p fetch(Object)
p fetch(BasicObject)
p Bare.const_get("::Addrinfo")
