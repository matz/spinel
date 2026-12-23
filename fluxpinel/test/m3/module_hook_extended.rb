# included, extended and prepended that a module gets from a module it extends
module Hooks
  def included(base) = puts("included #{base}")
  def extended(base) = puts("extended #{base}")
  def prepended(base) = puts("prepended #{base}")
end
module Plugin
  extend Hooks
end
class A; include Plugin; end
class B; extend Plugin; end
class C; prepend Plugin; end
module Own; extend Hooks; def self.included(base) = (puts "own"; super); end
class D; include Own; end
def included(base) = puts("object #{base}")
module Bare; end
class F; include Bare; end
