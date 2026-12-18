# A bound Kernel#respond_to? wrapper takes the builtin's counts though a
# module's def of the name is included under a condition elsewhere.
module Probe
  define_method(:plain_respond_to?, Kernel.instance_method(:respond_to?))
  def respond_to?(name, include_all = false)
    name == :magic || super
  end
  def hidden = 1
  private :hidden
end
class Thing
  include Probe
end
t = Thing.new
p t.respond_to?(:magic), t.plain_respond_to?(:magic)
p t.plain_respond_to?(:hidden), t.plain_respond_to?(:hidden, true)
p t.respond_to?(:to_s), t.plain_respond_to?(:to_s)
class Own2
  include Probe if ARGV.size > 99
end
p Own2.new.respond_to?(:magic)
