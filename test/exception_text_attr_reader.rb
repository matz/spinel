# An exception class whose attribute reader has a name that the runtime
# answers for an exception itself: the class's reader comes first, as a def
# of the name does.
class Read < StandardError
  attr_reader :code, :message
  def initialize(m) = (@message = "read #{m}"; @code = 4)
end

class Access < StandardError
  attr_accessor :message
end

class Attr < StandardError
  attr :to_s
  def initialize(m)
    super
    @to_s = "attr #{m}"
  end
end

class State < StandardError
  attr_reader :cause, :backtrace
  def initialize(m)
    super
    @cause = :why
    @backtrace = ["here"]
  end
end

class Written < StandardError
  attr_reader :message
  def message=(v)
    @message = v
  end
end

class Sub < Read; end

class Up < Read
  def message = "up #{super}"
end

class Gone < Read
  undef message
end

def show
  p yield
rescue NoMethodError => e
  p e.name
end

begin
  raise Read, "a"
rescue Read => e
  show { e.message }
  show { e.code }
  show { e.inspect }
  show { e.public_send(:message) }
end

[Read, Access, Attr, Sub, Up, Gone, RuntimeError].each do |k|
  raise k, "b"
rescue => e
  show { e.message }
end

begin
  raise Access, "c"
rescue => e
  e.message = "set"
  show { e.message }
  e.message += "!"
  show { e.message }
end

begin
  raise State, "d"
rescue => e
  show { e.message }
  show { e.cause }
  show { e.backtrace }
end

begin
  raise Written, "e"
rescue => e
  show { e.message }
  e.message = "x"
  show { e.message }
end

m = Read.new("f").method(:message)
p m.arity, m.owner, m.call
p Read.instance_methods(false).sort
p [Read.new("g"), 3][0].message
