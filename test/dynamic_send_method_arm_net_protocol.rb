# A send by a run-time name whose arm is `method(<computed>)` after its splat
# is spread, on a receiver that may hold a class whose class is unknown: the
# arm is not a source `method(name)` capture, so it must not build a capture
# arm for every class method of the program (including net/protocol's unused
# Protocol.protocol_param, whose module_eval is refused).
require "net/http"
p :method
p Net::Protocol.name

def invoke(receiver, name, *args)
  receiver.public_send(name, *args)
end

p invoke(String, "new", "x")
