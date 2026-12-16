class Config
  HANDLER = ->(s) { s.size }
  JOIN = ->(a, b) { "#{a}-#{b}" }

  attr_accessor :untyped #: untyped
  attr_reader :pair

  def initialize
    @untyped = HANDLER
    @pair = JOIN
  end
end

config = Config.new
p config.untyped["four"]
p config.untyped.call("seven")
p config.pair["x", 2]
