# A protected method that a class defines twice, called from outside through a
# block after an earlier call that saw it public. The call past `protected`
# ran the method; it raises NoMethodError, and a call from an instance of the
# class still runs it.
def f
  yield
rescue NoMethodError => e
  e.message
end

class Gate
  def sh = 1
end
p f { Gate.new.sh }

class Gate
  def sh = 2
  protected :sh
  def ask(other) = other.sh
end
p f { Gate.new.sh }
p Gate.new.ask(Gate.new)

class SubGate < Gate
  def ask_up(other) = other.sh
end
p f { SubGate.new.sh }
p SubGate.new.ask_up(Gate.new)

class Outside
  def ask(other) = other.sh
end
p f { Outside.new.ask(Gate.new) }

class Gate
  public :sh
end
p f { Gate.new.sh }
p f { Outside.new.ask(Gate.new) }

class Twice
  def sh = 1
  def sh = 2
  protected :sh
end
p f { Twice.new.sh }

class Side
  class << self
    def sh = 1
    def sh = 2
    protected :sh
    def ask = sh
  end
end
p f { Side.sh }
p Side.ask
begin
  Side.sh
rescue NoMethodError => e
  puts e.message
end
