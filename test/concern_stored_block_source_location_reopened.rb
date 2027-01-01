# A program's own Proc#source_location may run the block that is asked.
class Proc
  def source_location = call
end

module Keeper
  def self.append_features(base)
    super
    base.class_eval(&@kept) if instance_variable_defined?(:@kept)
  end
  def self.keep(&block)
    block.source_location
    @kept = block
  end
  keep { puts "body" }
end

class Includer
  include Keeper
end
