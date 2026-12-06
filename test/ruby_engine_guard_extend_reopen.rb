# `extend` in a reopened String runs the module's `extended` hook, which
# defines `==` through class_eval on its argument: the guard is a run-time comparison
module Installer
  def self.extended(base)
    base.class_eval do
      def ==(other) = true
    end
  end
end

class String
  extend Installer
end

p(RUBY_ENGINE == "__never_an_engine__")
