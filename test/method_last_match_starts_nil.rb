# $~ is frame-local: a method starts with no match of its own, whatever
# its caller matched, and gives the caller's back when it returns.

def reads_only
  p $~
  p $1
end

def reads_then_matches
  p $~
  "bc" =~ /(c)/
  p $1
end

def matches_then_reads
  "de" =~ /(e)/
  p $~[0]
end

def calls_block(&b)
  b.call
end

def yields_once
  yield
end

"xa" =~ /(a)/
reads_only
reads_then_matches
matches_then_reads
p $1
calls_block { p $1 }
yields_once { p $1 }
p Regexp.last_match(1)

# a block's match is its caller's, and outlives the method that ran it
def runs_block_and_returns(&b)
  return b.call
end
runs_block_and_returns { "xy" =~ /(y)/ }
p $1

# a Proc reads and writes the registers of the frame it was made in, even
# when a method that starts empty calls it
def reads_then_calls(cb)
  p $1
  cb.call
  p $1
end
"za" =~ /(a)/
reads_then_calls(-> { p $1 })
reads_then_calls(-> { "q" =~ /(q)/ })
p $1

def matches_then_calls(cb)
  "m" =~ /(m)/
  cb.call
  p $1
end
"b" =~ /(b)/
matches_then_calls(-> { p $1; "w" =~ /(w)/ })
p $1

def passes_on(cb) = reads_then_calls(cb)
"c" =~ /(c)/
passes_on(-> { p [:passed, $1] })

# a method that starts empty and raises gives the caller's back
def reads_then_raises
  p $1
  raise "x"
end
"r" =~ /(r)/
begin
  reads_then_raises
rescue
  p $1
end

# a default lambda of a conversion method reads $~ where it is called
class ToIntDefault
  def to_int(cb = -> { $1 })
    "q" =~ /(q)/
    p cb.call
    1
  end
end
"o" =~ /(o)/
p Integer(ToIntDefault.new)
p $1
