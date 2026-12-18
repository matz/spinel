require "socket"
module Local
  Addrinfo = 42
end
def fetch(owner, name)
  owner.const_get(name)
end
p fetch(Local, "Addrinfo")
p fetch(Local, "::Addrinfo")
p fetch(Object, "Addrinfo")
p Object.const_get("::Addrinfo")
p Local.const_get("::Addrinfo", false)
p Object.const_get("::Local::Addrinfo")
p Object.const_defined?("::Addrinfo")
