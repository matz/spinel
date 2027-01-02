# A literal that spells an ivar reflection gives every computed send an arm
# for it. A method that yields, called on an ivar, is still found.
NAMES = %w[instance_variable_get].freeze

class State
  def record(name)
    yield
  end
end

class Recorder
  def initialize
    @state = State.new
  end

  def invoke(name)
    sym = name
    @state.record(sym) { 1 }
  end
end

class Forwarder
  def initialize(target)
    @target = target
  end

  def call_target(args) = @target.public_send(*args)
end

p NAMES.length, Recorder.new.invoke(:go)
