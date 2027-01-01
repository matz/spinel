require_relative "rescues"
p CextRescues.run, $!
begin
  raise "prior"
rescue => e
  CextRescues.run
  p $!.equal?(e)
end
1100.times { CextRescues.run }
p $!

begin
  begin
    raise "original"
  ensure
    CextRescues.run
    raise "replacement"
  end
rescue => e
  p e.cause&.message
end

# a throw that leaves an ensure under rb_protect
leave = lambda do
  raise "left"
ensure
  throw :out
end
catch(:out) { p CextRescues.protect(leave) }
begin
  raise "later"
rescue => e
  p e.cause
end
