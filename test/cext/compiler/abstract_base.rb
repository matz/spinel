require_relative "abstract_base"

class Longer < LongCell
  def initialize(value)
    super(value * 10)
  end
end

[LongCell, ShortCell, Longer].each do |klass|
  cell = klass.new(4)
  p klass, cell.read, cell.dup.read, cell.clone.read, klass.of(5).read, klass.allocate.read
end
p LongCell.new(1).is_a?(AbstractBase), Longer.ancestors.take(3)

def message
  yield
rescue TypeError => e
  puts e.message
end
message { AbstractBase.new(1) }
message { AbstractBase.allocate }
message { AbstractBase.of(1) }
message { AbstractBare.new(1) }
message { AbstractBare.of(1) }
message { AbstractBase.new }
message { AbstractBare.new(p(:first), p(:second)) }
message { AbstractBare.allocate }
