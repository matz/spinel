# An instance_variable_set of a computed name, on a receiver nothing types,
# may write any object's ivar. An ivar boxed for it still reaches a method of
# its class that yields.
class State
  def record(name)
    value = yield
    [name, value]
  end
end

class Recorder
  def initialize
    @state = State.new
  end

  def invoke(name, args) = @state.record(name) { args.length }
  def method_missing(name, *args) = invoke(name, args)
  def respond_to_missing?(_name, _all = false) = true
end

# never made, so nothing says what @target is
class Forwarder
  def initialize(target)
    @target = target
  end

  def invoke(name, args) = @target.instance_variable_set(*args)
end

def never_called(target, args) = target.instance_variable_set(*args)

p Recorder.new.go(1, 2)
p Recorder.new.invoke(:stop, [])
