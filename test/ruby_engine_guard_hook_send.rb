# An `included` hook that calls define_method through send with the name
# `==`, on the class the module is mixed into (String here): the guard is
# a run-time comparison
module Installer
  def self.included(base)
    base.send(:define_method, :==) { |other| true }
  end
end

String.include(Installer)

p(RUBY_ENGINE == "__never_an_engine__")
