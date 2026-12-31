# `trap(sig, &blk)` installs the Proc it is handed: a method's block, a Proc in
# a variable, an ivar or a Hash, a Method. A handler argument is taken before a
# block, and with neither trap raises.
def hit(sig)
  Process.kill(sig, $$)
  sleep 0.05
end

def on(sig, &blk) = trap(sig, &blk)
def on_anon(sig, &) = Signal.trap(sig, &)
def on_each(*sigs, &blk) = sigs.each { |s| trap(s, &blk) }
def on_sent(sig, &blk) = Signal.send(:trap, sig, &blk)
def yielded(sig, &blk)
  yield 0
  trap(sig, &blk)
end

on("USR1") { |n| puts "on #{Signal.signame(n)}" }
hit "USR1"
on_anon(:USR2) { |n| puts "anon #{Signal.signame(n)}" }
hit "USR2"
on_each("USR1", "USR2") { |n| puts "each #{Signal.signame(n)}" }
hit "USR1"
hit "USR2"
on_sent("USR1") { puts "sent" }
hit "USR1"
count = 0
yielded("USR1") { count += 1 }
hit "USR1"
p count

class Watch
  def initialize(&blk) = @blk = blk
  def arm(sig) = trap(sig, &@blk)
end
Watch.new { puts "ivar" }.arm("USR1")
hit "USR1"

h = {a: proc { puts "hash" }}
trap("USR1", &h[:a])
hit "USR1"
p trap("USR1", &h[:a]).equal?(h[:a])
trap("USR1", &method(:puts))
trap("USR1", &->(n) { puts "lambda #{n.class}" })
hit "USR1"

trap("USR1", proc { puts "argument" }) { puts "block" }
hit "USR1"
trap("USR1", "IGNORE", &(puts "evaluated"; h[:a]))
hit "USR1"

def try
  yield
rescue ArgumentError, TypeError, SystemCallError => e
  puts "#{e.class}: #{e.message}"
end
try { on("USR1") }
try { trap("USR1") }
try { trap("USR1", &nil) }
try { trap("NOPE", &nil) }
try { trap("KILL", &nil) }
try { trap("USR1", &[3, nil][0]) }
p trap("USR1", "DEFAULT")

on("EXIT") { puts "at the end" }
puts "last line"
