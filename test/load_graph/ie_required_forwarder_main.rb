# The singleton class belongs to the module declared by the require.
require_relative "ie_required_forwarder_lib"

class << Spec
  def describe(name) = puts name
end
def describe(name) = Spec.describe(name)

class Group
end

KEPT = []
def keep(&block) = KEPT << block
keep { describe("stored") }
KEPT.each { |block| Group.new.instance_exec(&block) }
