# IO.pipe with a block, called on a value that holds IO (a method's
# answer, a local, a local that may be nil, a class value that may be
# another class with a pipe of its own), yields the pair and closes it.
def id(v) = v
id("emi") if ARGV.size > 99

class Plumber
  def self.pipe = yield(:plumber)
end

pr = proc { |r, w| w.write("pr"); w.close; r.read }
p id(IO).pipe(&pr)
k = IO
p(k.pipe { |a, b| b.write("k"); b.close; a.read })
n = IO
n = nil if ARGV.size > 99
p(n.pipe { |a, b| b.write("n"); b.close; a.read })
[IO, Plumber].each do |cls|
  p(cls.pipe { |a, b = nil| b ? (b.write("each"); b.close; a.read) : a })
end
p(Plumber.pipe { |x| x })
