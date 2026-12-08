# A RUBY_ENGINE guard stays when a module mixed into String has an
# `extend` that runs a hook (`extended`) defining the operator the guard
# calls on the module
module Installer
  def self.extended(base)
    base.class_eval do
      def ==(other) = true
    end
  end
end

module Mix
  extend Installer
end

String.prepend(Mix)

p(RUBY_ENGINE == "__never_an_engine__")
p "a" == "b"
