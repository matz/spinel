# puts and print through an object $stdout holds call the write that stands
# then, one line a call or the line and its newline together as that write's
# arity asks; once the class has none, $stdout takes the object no longer.
class Tap
  def write(*parts)
    STDOUT.puts "all #{parts.inspect}"
    1
  end
end
class Tap2 < Tap; end
def say(io)
  $stdout = io
  print "q"
  puts "r"
  puts [1, "s"]
ensure
  $stdout = STDOUT
end
t = Tap.new
u = Tap2.new
say(t)
say(u)
class Tap
  def write(text)
    STDOUT.puts "one #{text.inspect}"
    1
  end
end
say(t)
say(u)
class Tap
  remove_method :write
end
[t, u].each do |io|
  begin
    say(io)
  rescue TypeError => e
    puts e.message
  end
end
class Tap
  def write(a, b = nil)
    STDOUT.puts "opt #{a.inspect} #{b.inspect}"
    1
  end
end
say(t)
say(u)
