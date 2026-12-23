# a program's own Location#to_s is its implicit text, and reading
# backtrace_locations does not call it
class Thread::Backtrace::Location
  def to_s = raise("own to_s")
  def inspect = "INS"
end

def raise_here
  raise "x"
end

begin
  raise_here
rescue => e
  l = e.backtrace_locations
  p l.first
  begin
    puts "#{l.first}"
  rescue RuntimeError => r
    p r.message
  end
end

# ...also where the program has its own Location#to_s
begin
  raise_here
rescue => e2
  y = RuntimeError.new("y")
  y.set_backtrace(e2.backtrace_locations)
  p y.backtrace.first.sub(/\A.*\//, "").start_with?("exception_location_own_to_s.rb:")
end
