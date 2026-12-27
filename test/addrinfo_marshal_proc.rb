require "socket"
# Marshal.load with a proc that puts another address or port in an Addrinfo's dump
class Port; def initialize(s) = @s = s; def to_str = @s; end
D = Marshal.dump(Addrinfo.tcp("127.0.0.1", 80))
def try(label, port)
  r = Marshal.load(D, proc { |v| v.is_a?(String) && v == "80" ? port : v })
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}"
end
r = Marshal.load(D, proc { |v| v.is_a?(Array) && v.size == 2 ? ["127.0.0.2", "81"] : v })
p r
try "to_str", Port.new("80")
try "nul", Port.new("80\0BAD")
try "service", Port.new("http")
try "string service", "http"
try "integer", 81
try "nil", nil
try "object", Object.new
try "symbol", :x
