# spinel: gc-stress
# The converted Hash must survive the allocation of the keyword rest Hash.
class Source
  def self.to_hash
    p :converted
    {x: 2}
  end
end
class Invalid
  def self.to_hash
    p :invalid
    nil
  end
end
def later
  p :block
  proc { 3 }
end
def sink(**values, &block)
  p values
  p block.call
end
def deliver(value)
  sink(**value, &later)
rescue TypeError => e
  p e.message
end
deliver(Source)
deliver(Invalid)
deliver(nil)
deliver(1)
