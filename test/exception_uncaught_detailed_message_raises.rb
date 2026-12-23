# A detailed_message that raises, or answers no String, leaves the report of
# an uncaught exception the class's name.
class Bad < StandardError
  def detailed_message(**) = nil
end
class Fails < StandardError
  def detailed_message(**) = raise("inside")
end
at_exit { raise Bad, "late" }
raise Fails, "boom"
