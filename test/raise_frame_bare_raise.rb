# A bare raise where no exception is being handled raises a RuntimeError
# whose backtrace starts at its own line; one inside a rescue raises the
# handled exception again, which keeps the frame it had.
def bare = raise

begin
  bare
rescue => e
  p e.message
  puts e.backtrace.first
end

def again
  yield
rescue
  raise
end

begin
  again { raise ArgumentError, "inner" }
rescue => e
  puts e.backtrace.first
end

begin
  begin
    raise IOError, "io"
  rescue
    [1].each { raise }
  end
rescue => e
  puts e.backtrace.first
end
