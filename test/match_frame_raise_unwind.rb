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
