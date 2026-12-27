require "socket"
# as is one that an alias in Socket's singleton class makes
class << Socket
  def my_get(name) = [:mine, name]
  alias const_get my_get
end
p Socket.const_get(:AF_INET)
