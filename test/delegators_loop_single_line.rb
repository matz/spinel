# The loop over a table of names with its delegator in a one-line block:
# the block's statements are the forms, whatever surrounds them on the line.
require "forwardable"
class Core
  def a = :core_a
  def b = :core_b
end
class Shell
  extend Forwardable
  NAMES = %i[a b].freeze
  NAMES.each { |name| def_instance_delegators :core, :"#{name}" }
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.a, s.b, Shell.instance_methods(false).sort
