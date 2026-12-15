ONE = lambda { |s| puts s.upcase }
TWO = lambda { |e, t| puts "#{t}: #{e.message}" }
BOTH = lambda { |v| puts v.to_s * 2 }

def one = ONE
def two = TWO
def both = BOTH

one.call("bad")
two.call(ArgumentError.new("bad"), "app")
BOTH.call(3)
both.call("x")

class Config
  HANDLER = ->(e, t) { puts "#{t}: #{e.message}" }

  attr_reader :reader
  attr_accessor :accessor
  attr_accessor :untyped #: untyped
  attr_accessor :handler

  def initialize
    @reader = HANDLER
    @accessor = HANDLER
    @untyped = HANDLER
  end
end

class Server
  def initialize(config)
    @config = config
  end

  def report(error, context)
    handler = @config.untyped
    handler.call(error, context)
  end
end

config = Config.new
config.reader.call(ArgumentError.new("bad"), "reader")
config.accessor.call(ArgumentError.new("bad"), "accessor")
config.untyped.call(ArgumentError.new("bad"), "untyped")
handler = config.reader
handler.call(ArgumentError.new("bad"), "local")
Server.new(config).report(RuntimeError.new("boom"), "server")
config.handler = ->(s) { puts s.upcase }
config.handler.call("writer")
