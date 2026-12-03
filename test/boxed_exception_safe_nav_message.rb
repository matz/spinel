# A safe-navigation message read on a boxed value that may be an
# exception (an element of a mixed Array): an exception answers the
# message it keeps, nil answers nil, and anything else goes through the
# call.

e = RuntimeError.new("e")
begin
  raise e
rescue => c
  p [1, [c.cause, 1][0]&.message]
  x = [c.cause, 1][0]&.message
  p x
  p [c, 1][0]&.message
  p [1, [c, 1][0]&.message&.upcase]
  p(([c.cause, 1][1]&.message rescue "no message"))
end

begin
  begin
    raise "inner"
  rescue
    raise "outer"
  end
rescue => c
  p [1, [c.cause, 1][0]&.message]
  p [1, [c.cause, 1][0].message]
  p [1, [c.cause, 1][0]&.to_s]
end
