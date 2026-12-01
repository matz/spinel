# The table's owner declared twice in the body, the second declaration
# changing the table (`NAMES << :b`): only one bare declaration of the owner
# is read, so the loop is left as written and refused.
require "forwardable"
class Shell
  extend Forwardable
  class Core
    NAMES = [:a]
    def a = :core_a
    def b = :core_b
  end
  class Core
    NAMES << :b
  end
  Core::NAMES.each { |name| def_instance_delegators :core, :"#{name}" }
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
