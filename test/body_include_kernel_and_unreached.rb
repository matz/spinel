# Method-body mixins that still compile: include Kernel (every class has it
# already), a hook-bearing include in a class method nothing calls, and a
# hook body that includes another module into its base.
class A
  def self.setup = include(Kernel)
end
A.setup
p A.include?(Kernel)

module Loud
  def self.included(base) = puts("included in #{base}")
end
class B
  def self.never = include(Loud)
end
p B.include?(Loud)

module Helpers
  def helper = :helper
end
module Plugin
  def self.included(base)
    base.include Helpers
  end
end
class C
  include Plugin
end
p C.new.helper
