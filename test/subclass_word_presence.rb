# A subclass's own visibility word answers for the method it inherits wherever the program asks for it: a call, a
# respond_to?, a public_method and a public_send, through a class value or an instance, before and after the superclass
# defines the method again.

def t = (yield rescue $!.message)

class Early
  class << self
    def x(a = 0) = [:early, a]
    private :x
  end
  def y(a = 0) = [:early, a]
  private :y
end
class Opened < Early
  class << self
    public :x
  end
  public :y
end
class Closed < Early; end

def answers(k) = k.respond_to?(:x)
def answers_i(o) = o.respond_to?(:y)
def captured(k) = k.public_method(:x).call
def sent(k) = k.public_send(:x)
def sent_i(o) = o.public_send(:y)

[Opened, Early, Closed].each do |k|
  p [answers(k), t { captured(k) }, t { sent(k) }, answers_i(k.new), t { sent_i(k.new) }]
end

class Early
  def self.x(a = 0) = [:late, a]
  public def y(a = 0) = [:late, a]
end

[Opened, Early, Closed].each do |k|
  p [answers(k), t { captured(k) }, t { sent(k) }, answers_i(k.new), t { sent_i(k.new) }]
end
