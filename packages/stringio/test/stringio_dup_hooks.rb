require "stringio"
# dup and clone run the subclass's copy hooks on the copy.
class Tagged < StringIO
  attr_accessor :tags
  def initialize(s)
    super
    @tags = [1]
  end
  def initialize_copy(o)
    super
    @tags = o.tags.dup
  end
end
a = Tagged.new(+"a")
b = a.dup
b.tags << 2
c = a.clone
c.tags << 3
p a.tags, b.tags, c.tags

class Logged < StringIO
  attr_reader :log
  def initialize(s)
    super
    @log = []
  end
  def initialize_dup(o)
    super
    @log = [:dup, o.pos]
  end
  def initialize_clone(o)
    super
    @log = [:clone]
  end
end
d = Logged.new(+"xyz")
d.read(1)
p d.dup.log, d.clone.log, d.log, d.dup.read

class Both < StringIO
  attr_reader :log
  def initialize(s)
    super
    @log = []
  end
  def initialize_dup(o)
    super
    @log << :dup
  end
  def initialize_copy(o)
    super
    @log = [:copy]
  end
end
p Both.new(+"b").dup.log, Both.new(+"b").clone.log

# a StringIO opened on a frozen String takes no write, whatever its copy
# reopens the two on
a = StringIO.new("abc".freeze)
b = a.dup
b.reopen(+"xyz", "r+")
[a, b].each do |io|
  io.write("A")
  puts io.string
rescue IOError => e
  puts e.message
end
p a.closed_write?, b.closed_write?
