# Float#round and Integer#round with a digit count that is not an
# Integer for sure evaluate the half: keyword before they raise.
def mode
  puts "mode evaluated"
  :up
end
digits = nil
begin
  p 2.5.round(digits, half: mode)
rescue TypeError => e
  p e.message
end
begin
  p 25.round(digits, half: mode)
rescue TypeError => e
  p e.message
end
d = [1, "x"][ARGV.size]
p 2.25.round(d, half: mode)
p 25.round(-d, half: mode)
d = "x" if ARGV.size > 9
