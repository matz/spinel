# A send by a run-time name on a receiver that may be an object with a singleton method: that object answers its own
# method, and another object of its class takes the name to method_missing.
class Plain
  def size = 2
end
class Proxy
  def method_missing(name, *args) = [:proxy, name, args]
  def respond_to_missing?(*) = true
end
def call_send(o, m, *args) = o.__send__(m, *args)
s = Proxy.new
def s.size = :own_size
[s, Proxy.new, Plain.new].each { |x| p call_send(x, :size) }
[s, Proxy.new].each { |x| p call_send(x, :other, 1) }
