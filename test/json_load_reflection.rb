# A Method reflection capture on a boxed receiver in a program that requires
# json: the run-time name arms include json's `load`, whose Kernel arm must
# not turn a wrapper's splatted arm into an unsupported bare `load`. The
# captured Method of a program class's own load takes its argument too.
require "json"

class Handler
  def call(arguments)
    arguments
  end
end

method = Kernel.instance_method(:public_method).bind(Handler.new).call(:call)
puts method.arity

class Loader
  def load(item) = "loaded:#{item}"
end

def capture(receiver, name)
  receiver.public_method(name)
end

captured = capture([Loader.new][0], :load)
puts captured.call("x")

begin
  Handler.new.public_method(:load)
rescue NameError => e
  puts e.class
end
