# Iterating a beginless Range raises TypeError, with a block that takes no
# parameter as with one, on a literal and on a Range held in a local.
begin
  (..1).each { }
rescue TypeError => e
  p e.message
end
begin
  (...3).each { puts "never" }
rescue TypeError => e
  p e.message
end
r = (..1)
begin
  r.each { puts "never" }
rescue TypeError => e
  p e.message
end
n = 0
(1..3).each { n += 1 }
p n
