# A file required only in a method's body loads when the method runs, which
# may be after a later def of the name its alias reads: here the def after the
# method's def is the one the alias captures in CRuby, and which one runs first
# depends on when the method is called, so the alias is still refused.
require_relative "alias_required_in_method_redefined_lib/app"

module Boot
  def self.start = require_relative("alias_required_in_method_redefined_lib/jobs")
end

module App
  def self.boot = "second"
end

Boot.start
puts App.boot
