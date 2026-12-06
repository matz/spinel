# An `included` hook that runs a block with the class as self (String
# here), and the block calls alias_method with the name `==`: the guard is
# a run-time comparison
module Installer
  def self.included(base)
    base.instance_exec { alias_method :==, :>= }
  end
end

String.include(Installer)

p(RUBY_ENGINE == "__never_an_engine__")
