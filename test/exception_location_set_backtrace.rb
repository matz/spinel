# set_backtrace given Locations stores the frames' own text, in a program that
# never asks a Location for it
def raise_here
  raise "q"
end

begin
  raise_here
rescue => x
end
e = RuntimeError.new("z")
e.set_backtrace(x.backtrace_locations)
p e.backtrace_locations.map(&:lineno).first, e.backtrace.first.sub(/\A.*\//, "")

# ...and a raise keeps them
begin
  raise e
rescue => r
  p r.backtrace.first.end_with?("'Object#raise_here'")
end
