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
