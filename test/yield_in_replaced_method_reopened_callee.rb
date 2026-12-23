# A class method that yields from a block it gives another method, both
# defined again after a call on a boxed class. The call in the first
# definition's proc form runs that definition's callee, as the call it is a
# copy of does.
class Conn
  def self.open(name)
    conn = new(name)
    conn.run { |c| yield c }
  end

  def self.proxy = Class.new(Conn)

  def initialize(name)
    @name = name
  end
  attr_reader :name

  def run
    yield self
  end
end

class Named < Conn
end

def label(klass, name) = klass.open(name) { |c| c.name }
p label([Conn, 3][0], "early")

class Conn
  def self.open(name, port = nil)
    conn = new(name)
    conn.run { |c| yield c }
  end

  def run
    return self unless block_given?
    begin
      yield self
    ensure
      @closed = true
    end
  end
  attr_reader :closed
end

p label([Conn, 3][0], "late")
p label([Named, 3][0], "subclass")
p Conn.open("direct", 80) { |c| [c.name, c.closed] }
p Conn.proxy.new("anonymous").run.name
