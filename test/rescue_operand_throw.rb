# Throw skips the rescue operand's normal end, even without an ensure.
def leave_match
  catch(:done) do
    begin
      raise "original"
    rescue (begin
              throw(:done, :left)
              StandardError
            end)
      puts "unexpected"
    end
  end
end
p leave_match
p $!
begin
  raise "outer"
rescue => outer
  p leave_match
  p $!.equal?(outer)
  begin
    raise "later"
  rescue => later
    p later.cause.equal?(outer)
  end
end
p $!
