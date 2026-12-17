# spinel: gc-stress
# Only the escaped lambda keeps the rebound receiver alive. No Binding
# is requested, and the helper's receiver roots are gone at collection.
class Captured
  def initialize(value)
    @value = value
  end

  def reader
    -> { -> { @value } }
  end
end

def escape
  make = Captured.new(["lexical"]).reader
  Captured.new(["rebound"]).instance_exec(&make)
end

saved = escape
GC.start
p saved.call
