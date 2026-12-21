# A required file that returns at its top level before some of its
# definitions: those it returned ahead of were never made, so defined?
# answers nil for them; a return whose condition is false leaves them made.
# So it is for a file required after the return, which is not loaded.
$LOAD_PATH.unshift File.join(__dir__, "required_file_return")
require "rfr_skipped"
p defined?(RfrSkipped)
p defined?(RfrSkipped::Inner)
p defined?(RfrEarly)
require "rfr_kept"
p defined?(RfrKept)
p RfrKept::Inner.new.name

class RfrTimer
  def tick = 1
end
require "rfr_unloaded"
p defined?(RfrDeep)
p RfrTimer.new.tick
