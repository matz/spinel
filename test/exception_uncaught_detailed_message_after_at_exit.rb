# The report asks for the program's detailed_message once the at_exit blocks have run.
$t = "before"
class E < StandardError
  def detailed_message(**) = (puts "asked"; $t)
end
at_exit { puts "hook"; $t = "after" }
raise E, "x"
