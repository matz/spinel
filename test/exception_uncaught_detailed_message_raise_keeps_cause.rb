# A detailed_message that raises with the exception as its cause leaves the
# exception's own cause as it was.
class E < StandardError
  def detailed_message(**) = raise("renderer", cause: self)
end
at_exit { p $!.message, $!.cause }
at_exit { raise E, "late" }
raise "main"
