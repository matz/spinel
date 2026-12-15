# A method's match does not outlive it when it leaves by a raise or a
# throw: the frame that rescues, ensures or catches keeps its own $~.

def boom
  "r" =~ /(r)/
  raise "x"
end

def deeper
  "d" =~ /(d)/
  boom
end

def thrower
  "t" =~ /(t)/
  throw :out
end

def rescues_inside
  "i" =~ /(i)/
  begin
    boom
  rescue
    p $1
  end
  p $1
end

"xa" =~ /(a)/
begin; boom; rescue; end
p $1
begin; deeper; rescue => e; p [e.message, $1]; end
begin
  begin; boom; ensure; p $1; end
rescue
end
catch(:out) { thrower }
p $1
rescues_inside
p $1
p Regexp.last_match(0)

# a proc's `return` and a block's `break` jump past the frame the same way
def ret_through(pr)
  "rt" =~ /(rt)/
  pr.call
  :unreached
end
def ret_home
  ret_through(proc { return :returned })
end
def brk_through(&b)
  "bk" =~ /(bk)/
  b.call
  :unreached
end
"a" =~ /(a)/
p ret_home, $1
p brk_through { break :broke }, $1
def deep_match(n) = n == 0 ? ("dm" =~ /(dm)/; $1) : deep_match(n - 1)
p deep_match(2), $1

# a method that starts with no match of its own, and raises before matching
def reads_then_raises
  p $1
  raise "x"
end
"rr" =~ /(rr)/
begin
  reads_then_raises
rescue
  p $1
end

# a rescue or a catch inside the method that matched keeps its frame, and a
# loop that StopIteration ends lands inside it too
def rescues_raise_inside
  "ri" =~ /(ri)/
  begin
    raise "x"
  rescue
    p $1
  end
  p $1
end
rescues_raise_inside
def catches_inside
  "ci" =~ /(ci)/
  catch(:x) { throw :x }
  p $1
  catch(:y) { thrower2 }
  p $1
end
def thrower2
  "t2" =~ /(t2)/
  throw :y
end
catches_inside
def loop_stops
  "ls" =~ /(ls)/
  loop { raise StopIteration }
  p $1
  i = 0
  loop { i += 1; raise StopIteration if i > 2 }
  p $1
end
loop_stops
p $1
