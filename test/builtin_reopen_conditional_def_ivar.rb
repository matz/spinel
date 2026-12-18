# A def under a run-time condition in a reopening of a builtin class reads
# and writes the value's instance variables as an unconditional one does.
class Array
  def mark(v) = (@x = v) if ARGV.size < 100
  def get = @x
end
a = [1]
a.mark(:q)
p a.get
p [2].get
class Hash
  unless ARGV.any? then def hmark(v) = (@h = v) end
  def hget = @h
end
h = {}
h.hmark(3)
p h.hget
class String
  if ARGV.size > 100
    def smark(v) = (@s = v)
  else
    def smark(v) = (@s = v * 2)
  end
  def sget = @s
end
s = +"abc"
s.smark(4)
p s.sget
begin
  "lit".smark(1)
rescue FrozenError => e
  p e.class
end
p 1
