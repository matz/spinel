require "stringio"
# A subclass's instance takes no operation until initialize calls super.
class Early < StringIO
  attr_reader :before
  def initialize(s)
    @before = (pos rescue 7)
    super(s)
  end
end
e = Early.new(+"abc")
p e.before, e.read

class Late < StringIO
  def initialize(s, go) = (super(s) if go)
end
def t
  p yield
rescue IOError => ex
  puts "#{ex.class}: #{ex.message}"
end
t { Late.new("q", false).read }
t { Late.new("q", false).gets }
t { Late.new("q", false).pos }
t { Late.new("q", false).string }
t { Late.new("q", false).lineno }
t { Late.new("q", false).write("x") }
t { Late.new("q", false).eof? }
t { Late.new("q", false).size }
t { Late.new("q", false).rewind }
t { Late.new("q", false).dup }
t { Late.new("q", false).close }
t { Late.new("q", false).closed? }
t { Late.new("q", false).flush }
t { Late.new("q", false).reopen("z") }
t { Late.new("q", true).read }
