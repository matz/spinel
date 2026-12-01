# A table named by another statement of the body (`NAMES << :b`), which may
# change it before the loop: the loop is left as written and refused.
require "forwardable"
class Core
  def a = :core_a
  def b = :core_b
end
class Shell
  extend Forwardable
  NAMES = [:a]
  NAMES << :b
  NAMES.each do |name|
    def_instance_delegators :core, :"#{name}"
  end
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
