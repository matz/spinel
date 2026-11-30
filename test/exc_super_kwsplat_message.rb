# super(**opts) from an exception subclass's initialize: no keywords pass no
# message (the class name), some pass their Hash as the message.
class KwError < StandardError
  def initialize(**opts)
    super(**opts)
  end
end

class MsgError < StandardError
  def initialize(msg = "default", **opts)
    super(msg, **opts)
  end
end

def show(label)
  e = yield
  p [label, e.class.name, e.message]
rescue TypeError => x
  p [label, :raised, x.class.name, x.message]
end

show(:kw_empty)  { KwError.new }
show(:msg_empty) { MsgError.new }
show(:msg_given) { MsgError.new("boom") }
show(:kw_given) { KwError.new(a: 1) }
