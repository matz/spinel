# warn(uplevel: 1) in a module's method that a class includes: the
# includer's copy of the method reports its caller's line, as the
# module's own def does.
module Helpers
  def old_api
    warn "old_api is deprecated", uplevel: 1
    :ok
  end
end
class A
  include Helpers
end
class B
  include Helpers
end
p A.new.old_api
p B.new.old_api
require_relative "warn_uplevel_include_copy_lib/helpers"
p Req.new.old_api
# a copy reached through another module's super, whose copy it hides
module Wrapper
  def old_api
    super()
  end
end
class D
  include Helpers
  include Wrapper
end
p D.new.old_api
# a class's own method reached through a prepended module's super
module Pre
  def api
    super
  end
end
class E
  prepend Pre
  def api
    warn "api is deprecated", uplevel: 1
    :e
  end
end
p E.new.api
