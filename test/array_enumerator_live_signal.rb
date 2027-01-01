# A signal reaches a walk of an Array's Enumerator whose block keeps adding to the Array.
class Stop < StandardError; end
trap("INT") { raise Stop, "stopped" }
a = [1]
e = a.each
n = 0
pid = nil
begin
  pid = spawn("sleep 0.1; kill -INT #{Process.pid}")
  e.each do |x|
    n += 1
    a << 0 if n < 150_000_000
  end
  puts "ran out"
rescue Stop => s
  puts s.message
end
Process.wait(pid)
