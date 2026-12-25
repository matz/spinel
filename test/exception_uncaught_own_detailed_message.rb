# The report of an uncaught exception shows what the program's own
# detailed_message answers, with no class after it; the at_exit block's
# error does the same.
class Own < StandardError
  def detailed_message(highlight: false, **opts) = "own #{highlight} #{opts}\nsecond line"
end
at_exit { raise Own, "late" }
at_exit { puts "exiting" }
raise Own, "boom"
