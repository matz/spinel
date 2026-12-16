# A program that loads net/protocol and json compiles even though the
# module_eval in Net::Protocol.protocol_param is never called: a Symbol
# that `new` passes to one class's initialize must not reach JSON's
# to_proc reader as a send of every method name. No network is used.
require "uri"
require "net/protocol"
require "json"

url = ["http://example.com/", "a"].reduce { |x, y| x + y }
puts URI.parse(url)

one = ["http://example.com/b"].inject { |x, y| x + y }
puts URI.parse(one)

joined = ["http://example.com", "c", "d"].reduce { |x, y| File.join(x, y) }
u = URI.parse(joined)
puts u
puts u.host
puts u.path
puts JSON.generate({ "url" => u.to_s })
