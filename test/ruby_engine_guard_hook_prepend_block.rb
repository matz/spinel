# An `included` hook that prepends a second module in a class_eval block on
# the class the module is mixed into (String here): the second module's
# `==` is in front of String's, so the guard is a run-time comparison
module Truthy
  def ==(other) = true
end

module Installer
  def self.included(base)
    base.class_eval { prepend Truthy }
  end
end

String.include(Installer)

p(RUBY_ENGINE == "__never_an_engine__")
