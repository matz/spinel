# A stored block a program can run itself keeps its body, even where a hook's
# copy of it has already run in an includer. Each module stores under its own name.
module ByReader
  def self.append_features(base)
    super
    base.class_eval(&@by_reader) if instance_variable_defined?(:@by_reader)
  end
  def self.keep(&block)
    @by_reader = block
  end
  def self.block = @by_reader
  keep { puts "by reader" }
end

module ByGet
  def self.append_features(base)
    super
    base.class_eval(&@by_get) if instance_variable_defined?(:@by_get)
  end
  def self.keep(&block)
    @by_get = block
  end
  keep { puts "by instance_variable_get" }
end

module BySend
  def self.append_features(base)
    super
    base.class_eval(&@by_send) if instance_variable_defined?(:@by_send)
  end
  def self.keep(&block)
    @by_send = block
  end
  keep { puts "by send" }
end

module ByAttr
  class << self
    attr_reader :by_attr
  end
  def self.append_features(base)
    super
    base.class_eval(&@by_attr) if instance_variable_defined?(:@by_attr)
  end
  def self.keep(&block)
    @by_attr = block
  end
  keep { puts "by attr_reader" }
end

module ByKeeper
  def self.append_features(base)
    super
    base.class_eval(&@by_keeper) if instance_variable_defined?(:@by_keeper)
  end
  def self.keep(&block)
    block.call
    @by_keeper = block
  end
  keep { puts "by the keeping method" }
end

module ByBinding
  def self.append_features(base)
    super
    base.class_eval(&@by_binding) if instance_variable_defined?(:@by_binding)
  end
  def self.keep(&block)
    @by_binding = block
    binding.local_variable_get(:block).call
  end
  keep { puts "by binding" }
end

class Includer
  include ByReader
  include ByGet
  include BySend
  include ByAttr
  include ByKeeper
  include ByBinding
end

ByReader.block.call
ByGet.instance_variable_get(:@by_get).call
BySend.send(:instance_variable_get, "@by_send").call
ByAttr.by_attr.call
