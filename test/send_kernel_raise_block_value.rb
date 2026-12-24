# Kernel's raise reached through a send on a receiver, as the value of a
# block whose yield is read beside blocks of other kinds: it never returns
def t
  v = yield
  p v
rescue StandardError => e
  p e.message
end
k = ArgumentError
k = nil if ARGV.size > 99
t { false.send(:format, "%d", 11) }
t { 1.send(:raise, k, "boom") }
t { 3.send(:sleep, 0) }
t { "s".send(:fail, "failed") }
