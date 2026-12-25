# messages that render to nothing are not written: a closed $stderr does not
# raise for them, in a program with threads as well
f = File.open("/dev/null", "w")
$stderr = f
f.close
e = []
def try
  yield
  puts "ok"
rescue IOError
  puts "IOError"
end
try { warn(e, e) }
try { warn(e) }
try { warn(*e, *e) }
Thread.new { try { warn(e, e) } }.join
