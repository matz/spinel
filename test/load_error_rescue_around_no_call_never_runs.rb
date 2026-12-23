# `begin ... rescue LoadError ... end` around statements that call nothing
# (a require resolved ahead of the run, then a constant set from a class,
# as Action Dispatch picks its Headers class): the clause never runs, and the
# constant is the one class, whose `new` is a plain constructor call. A
# rescue around a call that does raise LoadError still runs.
class Headers
  def initialize = @h = {}
  def size = @h.size
  def kind = :rack3
end

class HeaderHash
  def initialize = @h = { "a" => 1 }
  def size = @h.size
  def kind = :rack2
end

class Response
  begin
    true
    Headers = ::Headers
  rescue LoadError
    true
    Headers = ::HeaderHash
  end

  def initialize = @headers = Headers.new
  def headers = @headers
end

def load_it(name) = raise(LoadError, "cannot load such file -- #{name}")

fallback = begin
  load_it("rack/headers")
  :loaded
rescue LoadError => e
  e.message
end

r = Response.new
p r.headers.kind, r.headers.size, Response::Headers, fallback
