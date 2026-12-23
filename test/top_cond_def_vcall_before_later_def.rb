# A top-level def under a condition, called as a bare word before a later
# unconditional def of the same name: the call answers the version that
# has run, or raises NameError where none has.
if ARGV.empty? then def g = 1 end
p g
def g = 2
p g

if ARGV.empty?
  def k = 10
end
def h = k + 10
p h
def k = 20
p h

if ARGV.size > 5 then def z = 1 end
begin
  p z
rescue NameError => e
  puts e.class
end
def z = 3
p z
