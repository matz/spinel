# A call on a receiver of several classes, one of whose methods of the name
# cannot take the call's arguments: its arm only raises ArgumentError, so its
# return is no answer to the call. Joined in, Client#request's Resp stood
# beside Ctx's Integer and @value came out boxed; where the arm that binds
# was not typed yet, Resp alone typed the call, and a parameter handed the
# value was bound to Resp. `make infer-test` reads @value's type from
# --emit-rbs.
class Resp
  def body = "rb"
end

class Client
  def request(verb, url) = Resp.new
end

class Ctx
  attr_reader :request
  def initialize(r) = @request = r
end

class Holder
  attr_reader :value
  def initialize(ctx) = @value = ctx.request
end

p Client.new.request("GET", "u").body
h = Holder.new([Ctx.new(41), Client.new][ARGV.size])
p h.value + 1
