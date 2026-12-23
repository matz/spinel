# The ensure is handling the inner exception. Its class, message and
# identity must all come from that exception, even inside another rescue.
def origin(error)
  raise error
end
inner = TypeError.new("inner")
begin
  begin
    raise ArgumentError, "outer"
  rescue ArgumentError
    begin
      origin(inner)
    ensure
      raise
    end
  end
rescue TypeError => e
  puts :type, e.message
  p e.equal?(inner), e.backtrace.first.include?("origin")
rescue ArgumentError => e
  puts :argument, e.message
end
p $!

# A traced frozen exception is re-raised as an unfrozen copy.
begin
  raise "caught"
rescue => frozen_error
  frozen_error.freeze
  begin
    raise
  rescue => copy
    p copy.equal?(frozen_error), copy.frozen?, copy.backtrace == frozen_error.backtrace
  end
end
