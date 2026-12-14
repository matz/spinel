# A reader of the Float end still constructs the entire Range once.
def lower(fail = false)
  puts :lower
  raise "stop" if fail
  1
end

def upper
  puts :upper
  2.5
end

p (lower..upper).end
p (lower...upper).last
begin
  p (lower(true)..upper).end
rescue RuntimeError => e
  puts e.message
end

span = (1..2.5)
p span.end, span.last
