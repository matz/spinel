# $_ is a method frame's own: a method's gets sets its $_ and not its
# caller's, and a method starts with none of its caller's.
def helper
  gets
  $_
end

def reader = $_

def writer
  $_ = "written"
  :done
end

def raiser
  gets
  $_.length
  raise "out"
end

def nested
  gets
  [helper, $_]
end

gets
p $_
p helper
p $_
p reader
p writer, $_
begin
  raiser
rescue => e
  p e.message
end
p $_
p nested
p $_
