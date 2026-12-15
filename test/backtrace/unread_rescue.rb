# A debug build names the frames of a rescued exception when its backtrace
# is read: naming them starts atos or addr2line, which a rescue that never
# reads it (a Signal.trap's Interrupt, a retry loop) does not wait for.
def fail_once = raise("x")
e = nil
3.times do
  begin
    fail_once
  rescue => e
  end
end
puts "rescued"
puts e.backtrace.size > 0 if ARGV[0] == "read"
