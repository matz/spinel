# Mutex#sleep with no timeout, and no other thread left that could wake main,
# is CRuby's deadlock fatal, raised with the Mutex held again.
m = Mutex.new
Thread.new { Thread.stop }
begin
  m.synchronize { m.sleep }
rescue Exception => e
  p [e.class, e.message.lines.first.chomp]
end
p m.locked?
