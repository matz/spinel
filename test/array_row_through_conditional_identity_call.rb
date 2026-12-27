# A store into a row reached through a method that answers its argument back
# makes the row hold what is stored, where the def is under a condition too.
if !ARGV.any? then def id(v) = v else 7 end
s = ["a b".split]
unless ARGV.any? then id(s)[0] << 1 end
p s

def again(v) = v
if ARGV.empty? then def again(v) = v end
t = ["c d".split]
again(t)[0] << 2.5
p t

if ARGV.any?
  def pick(a, b) = b
else
  def pick(a, b) = b
end
u = ["e f".split]
pick(1, u)[0].push(:g)
p u

class Holder
  if ARGV.empty? then def keep(v) = v end
end
w = [[1]]
Holder.new.keep(w)[0] << "x"
p w
