# A class value's new reaching an initialize with versions whose parameter
# an annotation seeds bool: the entry's arm for another class is never run.
class GadgetError < StandardError
  attr_reader :gadget
  def initialize(message, gadget = nil)
    super(message)
    @gadget = gadget
  end
end

class Gadget
  def initialize(error_name) = @error_name = error_name
  def fail! = raise(Object.const_get(@error_name).new("bad gadget", self))
end

def try(gadget)
  gadget.fail!
rescue GadgetError => e
  p [e.message, e.gadget.class]
end

class WidgetError < StandardError
  def initialize(message = "WidgetError")
    super(message)
  end
end
class WidgetMissing < WidgetError; end

try(Gadget.new(:GadgetError))
p WidgetMissing.new.message

class WidgetMissing
  attr_reader :quiet
  #: (?String, ?bool) -> void
  def initialize(message = "WidgetMissing", quiet = false)
    @quiet = quiet
    super(message)
  end
end

w = WidgetMissing.new("w")
p [w.message, w.quiet]
try(Gadget.new(:GadgetError))
