# ... and by the hash and eql? of the nearest reopened builtin class above it.
class StandardError
  def hash = 7
  def eql?(o) = message == o.message
end
class KeyError
  def hash = 8
end
class My < ArgumentError
  def eql?(o) = true
end
class Own < StandardError; end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
a, b, c, d = get(My), get(My, "z"), get(Own), get(Own)
p [a, b].uniq.size, {a => 1}[b], [c, d].uniq.size, {c => 1}[d]
p({get(KeyError) => 1}[get(KeyError)], {get(KeyError) => 1}[c], {get(IOError) => 1}[c], {get(IOError, "y") => 1}[c])
s = get(NotImplementedError)
p({s => 1}[get(NotImplementedError)], {s => 1}[s])
