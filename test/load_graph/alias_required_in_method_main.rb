# A file required only in a method's body loads no earlier than the method's
# def runs: a def ahead of that def is in effect when the file's alias reads
# the name, though no top-level require places the file.
require_relative "alias_required_in_method_app"

module Boot
  def self.start = require_relative("alias_required_in_method_jobs")
end

Boot.start
puts App.boot
puts App.boot_without_jobs
