# Kernel#warn to a $stderr that takes no writes raises, as IO#write does
def try
  p yield
rescue IOError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end

f = File.open("/dev/null", "w")
f.close
$stderr = f
e = []
try { warn "a" }
try { warn "a", "b" }
try { warn ["a", "b"] }
try { warn "" }
try { warn "a", uplevel: 0 }
try { warn "a", category: :experimental }
try { warn }
try { warn e }

r, w = IO.pipe
w.close
$stderr = w
try { warn "a" }
$stderr = r
try { warn "a" }
r.close
$stderr = File.open("/dev/null", "r")
try { warn "a" }
try { warn e }

# the process's own stream, once closed, still takes warn's lines
$stderr = STDERR
STDERR.close
try { warn "a" }
try { $stderr.puts "a" }
