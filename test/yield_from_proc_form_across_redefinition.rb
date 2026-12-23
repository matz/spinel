# A block a class method hands on yields to its caller's block. The class
# method runs before and after the method it calls is defined again, on a
# class with an anonymous subclass, and its proc form (a call on a boxed
# class) hands the block to that dispatch as a proc.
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

def label(klass, name) = klass.open(name) { |c| c.name }
p label([Conn, 3][0], "early")

class Conn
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
p Conn.open("direct") { |c| [c.name, c.closed] }
p Conn.proxy.new("anonymous").run.name
