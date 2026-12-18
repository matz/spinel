require "socket"
class Bare < BasicObject; end
class Other; end
def fetch(owner)
  owner.const_get(:Addrinfo)
rescue NameError => e
  e.message
end
p fetch(Bare)
p fetch(Other)
p fetch(Object)
p fetch(BasicObject)
