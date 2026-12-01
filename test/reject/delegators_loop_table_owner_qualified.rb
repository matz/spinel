# The table's owner named by a bare constant, `Core::NAMES`, where the body
# also holds `class Other::Core`: a declaration under another path is not the
# owner, and two declarations of the one name would each hold a table, so
# only a single bare `class Core` of the body is read; here the loop is left
# as written and refused, the body having both.
require "forwardable"
module Other; end
class Other::Core
  NAMES = [:a]
end
class Core
  NAMES = [:b]
  def a = :core_a
  def b = :core_b
end
class Shell
  extend Forwardable
  Core::NAMES.each do |name|
    def_instance_delegators :core, :"#{name}"
  end
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
