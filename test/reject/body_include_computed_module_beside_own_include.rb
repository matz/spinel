# Another class defines an `include` of its own. The class method's bare
# `include` is still Module's: refused as it is without that class, where the
# call used to be skipped and respond_to? answered false.
class Other; def include(x) = x; end
module Helpers; def hello = 1; end
class App
  def self.mix(mod) = include(mod)
end
App.mix(Helpers)
p App.new.respond_to?(:hello)
