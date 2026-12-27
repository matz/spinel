# An exception class whose attr_reader or attr is a method of the program's:
# the call in the class body runs that method, and no reader is declared.
class Own < StandardError
  def self.attr_reader(*names) = puts("own #{names.inspect}")
  attr_reader :message
  def initialize(m) = @message = "own #{m}"
end

class Heir < Own
  attr_reader :message, :code
end

module Words
  def attr(*names) = puts("words #{names.inspect}")
end

class Extended < StandardError
  extend Words
  attr :message
  def initialize(m) = @message = "extended #{m}"
end

class Singleton < StandardError
  class << self
    def attr_reader(*names) = puts("singleton #{names.inspect}")
  end
  attr_reader :message
end

class Defined < StandardError
  define_singleton_method(:attr_reader) { |*names| puts "defined #{names.inspect}" }
  attr_reader :message
end

class Aliased < StandardError
  class << self
    alias_method :attr_reader, :attr_writer
  end
  attr_reader :message
end

# (attr_accessor is the builtin here)
class Plain < StandardError
  attr_accessor :message
  def initialize(m) = @message = "plain #{m}"
end

class Setter < StandardError
  def message=(value)
    @message = value
  end
end

[Own, Heir, Extended, Singleton, Defined, Aliased, Plain].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
p Heir.instance_methods(false), Extended.instance_methods(false)

p Plain.instance_method(:message).parameters, Plain.instance_method(:message).arity
p Plain.instance_method(:message=).parameters, Plain.instance_method(:message=).arity
p Setter.instance_method(:message=).parameters
