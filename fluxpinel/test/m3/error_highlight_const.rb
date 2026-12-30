# ErrorHighlight is there before the program, and has no place for an
# error with no backtrace
p defined?(ErrorHighlight)
p ErrorHighlight::VERSION.is_a?(String)
p ErrorHighlight.spot(RuntimeError.new("x"))
p require("error_highlight")
class Thread::Backtrace::Location
  def spot(ex) = ErrorHighlight.spot(ex, backtrace_location: self)
end
begin
  raise "boom"
rescue => e
  p e.backtrace_locations.first.respond_to?(:spot)
end

def check_spot
  yield
rescue NameError => e
  spot = ErrorHighlight.spot(e)
  p spot.values_at(:first_lineno, :first_column, :last_lineno, :last_column, :snippet)
  p spot[:script_lines][spot[:first_lineno] - 1] == spot[:snippet]
  p e.backtrace_locations.first.spot(e) == spot
end
check_spot { nil.not_here }
check_spot { UnknownConstant }
check_spot { String::NotHere }
begin
  ErrorHighlight.spot(3)
rescue TypeError => e
  puts e.message
end
