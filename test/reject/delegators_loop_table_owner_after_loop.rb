# The table's owner declared in the body after the loop: at the loop's
# position `Core::NAMES` is the outer Core's table, not the one the later
# declaration writes, so only an owner declared ahead of the loop is read;
# here the loop is left as written and refused.
require "forwardable"
module Core
  NAMES = [:a]
end
class Shell
  extend Forwardable
  Core::NAMES.each { |name| def_instance_delegators :core, :"#{name}" }
  class Core
    NAMES = [:b]
    def a = :core_a
    def b = :core_b
  end
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
