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

# A hook of a module that M includes ran when M included it. Including M
# from a class method does not run it again, and M brings no method.
module Quiet
  def self.included(base) = puts("Quiet included in #{base}")
end
module Wrapper
  include Quiet
end
class D
  def self.setup = include(Wrapper)
end
class E < D; end
D.setup
puts "done"
