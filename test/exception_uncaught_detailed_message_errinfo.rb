# `$!` in a detailed_message the report asks: the error that ends the program,
# or the last one an at_exit block raised.
class E < StandardError
  def detailed_message(**) = "bang=#{$!&.message.inspect}"
end
at_exit { p $!.message }
at_exit { raise E, "late" }
at_exit { p $!.message }
raise E, "main"
