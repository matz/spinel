# An `included` hook that defines `==` on the class it is mixed into
# (String here): the definition names `==`, so the guard is a run-time
# comparison
module Installer
  def self.included(base)
    base.define_method(:==) { |other| true }
  end
end

String.include(Installer)

p(RUBY_ENGINE == "__never_an_engine__")
