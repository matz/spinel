# A computed read inside a lambda may run with the keeping module as self.
module Keeper
  def self.append_features(base)
    super
    base.class_eval(&@kept) if instance_variable_defined?(:@kept)
  end
  def self.keep(&block)
    @kept = block
  end
  keep { puts "by a lambda run as the module" }
end

class Includer
  include Keeper
end

class Reader
  def body
    -> { instance_variable_get(["@ke", "pt"].join).call }
  end
end
Keeper.instance_exec(&Reader.new.body)
