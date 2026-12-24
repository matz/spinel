# An include in a method body of a module that a local holds is refused in
# a class of the program also when no module of the program brings a method:
# the class does not get the constants of the module either. It compiled
# before, and `App::Limit` raised NameError where CRuby prints 5.
module Limits
  Limit = 5
end
class App
  def self.mix(mod) = include(mod)
end
App.mix(Limits)
p App::Limit
