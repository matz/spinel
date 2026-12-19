class Proxy
  def initialize(source) = (@source = source)
  def method_missing(name, *args, &block) = @source.send(name, *args, &block)
end
class Event
  attr_reader :log
  def initialize(name, options = {}, &block)
    @log = []
    @options = options
    px = Proxy.new(self)
    def px.transitions(opts = {}) = (puts "singleton #{opts.inspect}")
    px.instance_eval(&block) if block
  end
  def transitions(opts = {}) = (@log << opts)
end
class StateMachine
  attr_reader :events
  def initialize = (@events = {})
  def add_event(name, options, &block) = (@events[name] = Event.new(name, options, &block))
end
module Machines
  def self.for(klass)
    @m ||= {}
    @m[klass] ||= StateMachine.new
  end
end
class Base
  def events = @state_machine.events
  def initialize(klass)
    @klass = klass
    @state_machine = Machines.for(klass)
  end
  def event(name, options = {}, &block) = @state_machine.public_send(%i[add_event].first, name, options, &block)
end
module ClassMethods
  def aasm(&block)
    @aasm ||= Base.new(self)
    @aasm.instance_eval(&block) if block
    @aasm
  end
end
class Article
  extend ClassMethods
  aasm do
    event :publish do
      transitions from: :draft, to: :published
    end
  end
end
p Article.aasm.events[:publish].log
class Invoker
  attr_reader :subject, :record
  def initialize(subject, record) = (@subject, @record = subject, record)
  def run = record.instance_exec(&subject)
end
p Invoker.new(proc { self.class.name }, Article.aasm).run
q0 = Proxy.new(Object.new)
def q0.transitions(*) = :s0
p q0.transitions
q1 = Proxy.new(Object.new)
def q1.transitions(*) = :s1
p q1.transitions
q2 = Proxy.new(Object.new)
def q2.transitions(*) = :s2
p q2.transitions
q3 = Proxy.new(Object.new)
def q3.transitions(*) = :s3
p q3.transitions
q4 = Proxy.new(Object.new)
def q4.transitions(*) = :s4
p q4.transitions
q5 = Proxy.new(Object.new)
def q5.transitions(*) = :s5
p q5.transitions
q6 = Proxy.new(Object.new)
def q6.transitions(*) = :s6
p q6.transitions
q7 = Proxy.new(Object.new)
def q7.transitions(*) = :s7
p q7.transitions
q8 = Proxy.new(Object.new)
def q8.transitions(*) = :s8
p q8.transitions
q9 = Proxy.new(Object.new)
def q9.transitions(*) = :s9
p q9.transitions
q10 = Proxy.new(Object.new)
def q10.transitions(*) = :s10
p q10.transitions
q11 = Proxy.new(Object.new)
def q11.transitions(*) = :s11
p q11.transitions
q12 = Proxy.new(Object.new)
def q12.transitions(*) = :s12
p q12.transitions
q13 = Proxy.new(Object.new)
def q13.transitions(*) = :s13
p q13.transitions
q14 = Proxy.new(Object.new)
def q14.transitions(*) = :s14
p q14.transitions
q15 = Proxy.new(Object.new)
def q15.transitions(*) = :s15
p q15.transitions
q16 = Proxy.new(Object.new)
def q16.transitions(*) = :s16
p q16.transitions
