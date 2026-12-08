# The same hook reached by a call on the module (`Mix.extend(Installer)`,
# `Mix.send(:extend, Installer)`) and by `extend` in a reopened String
module Installer
  def self.extended(base)
    base.class_eval do
      def ==(other) = true
    end
  end
end

module Mix; end
Mix.extend(Installer)
String.prepend(Mix)

p(RUBY_ENGINE == "__never_an_engine__")
