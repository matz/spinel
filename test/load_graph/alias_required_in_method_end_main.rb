# A def in an END block stands ahead of the method that requires the file, but
# runs at exit: the alias in the file, which runs when the method does,
# captures the def in effect then, not the END block's.
require_relative "alias_required_in_method_app"

END { def App.boot = "end" }

module Boot
  def self.start = require_relative("alias_required_in_method_jobs")
end

Boot.start
puts App.boot
puts App.boot_without_jobs
