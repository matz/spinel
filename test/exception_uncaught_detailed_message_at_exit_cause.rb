# A detailed_message sees the cause, and answers for an error the runtime raised,
# in an at_exit block as in the program.
class ZeroDivisionError
  def detailed_message(**) = (puts "zero: #{message}"; "zero")
end
class E < StandardError
  def detailed_message(**) = (puts "cause: #{cause.inspect}"; "own")
end
at_exit { 1 / 0 }
at_exit do
  begin
    raise "inner"
  rescue
    raise E, "x"
  end
end
begin
  raise "first"
rescue
  raise E.new("y")
end
