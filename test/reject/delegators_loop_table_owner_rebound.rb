# The table's owner constant written again in the body (`Core = Other`)
# ahead of the loop over `Core::NAMES`: the owner at the loop's position is
# not the class declared under the name, so the loop is left as written and
# refused.
require "forwardable"
class Shell
  extend Forwardable
  class Core
    NAMES = [:a]
    def a = :core_a
    def b = :core_b
  end
  class Other
    NAMES = [:b]
    def a = :other_a
    def b = :other_b
  end
  Core = Other
  Core::NAMES.each { |name| def_instance_delegators :core, :"#{name}" }
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
