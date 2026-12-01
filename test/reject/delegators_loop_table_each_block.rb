# A table given by `each` with a block, which may answer something else
# (`break` with another Array): only `each(&method(:attr_reader))` leaves
# the table as the value, so the loop is left as written and refused.
require "forwardable"
class Core
  def a = :core_a
  def b = :core_b
end
class Shell
  extend Forwardable
  NAMES = [:a].each { break [:b] }
  NAMES.each do |name|
    def_instance_delegators :core, :"#{name}"
  end
  def initialize = @core = Core.new
  attr_reader :core
end
s = Shell.new
p s.respond_to?(:a), s.respond_to?(:b)
