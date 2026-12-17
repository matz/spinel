# A method under a run-time condition in a reopened builtin class (Array,
# String, Hash) that writes or reads an instance variable keeps it with the
# builtin value, as the reopening's own defs do.
class Array
  def mark(v) = (@x = v) if ARGV.size < 100
  def get = @x
end
class String
  unless ARGV.any?
    def tag(v) = (@t = v)
    def tagged = @t
  end
end
class Hash
  def note(v) = (@n = v) if ARGV.size < 100
  def note_or(d) = (@n || d) if ARGV.size < 100
end
a = [1]
p a.mark(:q)
p a.get
p [2].get
s = +"s"
s.tag(5)
p s.tagged
p "u".dup.tagged
h = {}
p h.note_or(0)
h.note(:k)
p h.note_or(0)
