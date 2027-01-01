# `method(:name)` on self, in a method of a base class, binds the override
# of the receiver's own class, also when that override has an entry of its
# own that the program's `has_capture_definitions` does not call versioned:
#   - a Method kept as a callback runs the subclass's `send_frame`;
#   - the same capture, unbound and bound to a subclass instance with
#     bind_call, runs it too.
#
# The program is a reduction of a client/server HTTP/2 library (igrigorik/http-2):
# the override only gets such an entry when other parts of the program are
# in play (a `require` of a package inside a method, among them), and no
# smaller program made it. Its files under method_capture_override_entry/ are
# nonsensical outside of that: they only have to run alike here and in CRuby.
require_relative "method_capture_override_entry/lib/http/2"

CLIENT = HTTP2::Client.new
OUT = "".b
CLIENT.on(:frame) { |bytes| OUT << bytes }

def send_request
  stream = CLIENT.new_stream
  stream.headers({ ":scheme" => "http", ":method" => "GET", ":authority" => "a:1", ":path" => "/" }, end_stream: true)
end

def benchmark
  require "benchmark"
end

send_request
unbound = CLIENT.captured
puts unbound.bind_call(CLIENT, { type: :headers, payload: [] }).inspect
bound = CLIENT.captured_bound
bound.call({ type: :data, payload: [] })
bound.super_method.call({ type: :ping, payload: [] })
puts OUT.bytesize > 0 ? "sent" : "nothing"
