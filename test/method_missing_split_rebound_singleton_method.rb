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
