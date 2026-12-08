# Exception#backtrace of a release build: the raise point's frame alone,
# as CRuby's first line reads (a --debug build gives every frame).
begin
  raise ArgumentError, "bad arg"
rescue => e
  puts e.class
  puts e.message
  puts e.backtrace.inspect
  puts e.backtrace.empty?
end
