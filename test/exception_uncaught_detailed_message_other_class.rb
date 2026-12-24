# Only the exceptions of the class that defines it show its detailed_message.
class Own < StandardError
  def detailed_message(**) = "own"
end
class Other < StandardError
  def message = "other's message"
end
at_exit { raise "first line\nsecond" }
raise Other
