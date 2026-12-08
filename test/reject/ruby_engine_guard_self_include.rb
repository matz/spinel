# `self.include` in the body of a reopened String mixes in a module that
# defines `!=`: the guard is a run-time comparison, and the include on
# self is refused
module Flip
  def !=(other) = false
end
class String
  self.include Flip
end
puts(RUBY_ENGINE != "__never__")
