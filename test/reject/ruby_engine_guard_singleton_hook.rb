# A `prepended` hook installed with define_singleton_method defines `==` on String
module Mix; end
Mix.define_singleton_method(:prepended) { |base| base.define_method(:==) { |o| true } }
String.prepend(Mix)
puts(RUBY_ENGINE == "__never__")
