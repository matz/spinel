class Hooked0
  def method_missing(name, *args) = "hooked0 #{name}"
  def respond_to_missing?(*) = true
end
Hooked0.new
class Hooked1
  def method_missing(name, *args) = "hooked1 #{name}"
  def respond_to_missing?(*) = true
end
Hooked1.new
class Hooked2
  def method_missing(name, *args) = "hooked2 #{name}"
  def respond_to_missing?(*) = true
end
Hooked2.new
class Hooked3
  def method_missing(name, *args) = "hooked3 #{name}"
  def respond_to_missing?(*) = true
end
Hooked3.new
class Hooked4
  def method_missing(name, *args) = "hooked4 #{name}"
  def respond_to_missing?(*) = true
end
Hooked4.new
class Hooked5
  def method_missing(name, *args) = "hooked5 #{name}"
  def respond_to_missing?(*) = true
end
Hooked5.new
class Hooked6
  def method_missing(name, *args) = "hooked6 #{name}"
  def respond_to_missing?(*) = true
end
Hooked6.new
class Hooked7
  def method_missing(name, *args) = "hooked7 #{name}"
  def respond_to_missing?(*) = true
end
Hooked7.new
class Hooked8
  def method_missing(name, *args) = "hooked8 #{name}"
  def respond_to_missing?(*) = true
end
Hooked8.new
class Hooked9
  def method_missing(name, *args) = "hooked9 #{name}"
  def respond_to_missing?(*) = true
end
Hooked9.new
class Hooked10
  def method_missing(name, *args) = "hooked10 #{name}"
  def respond_to_missing?(*) = true
end
Hooked10.new
class Hooked11
  def method_missing(name, *args) = "hooked11 #{name}"
  def respond_to_missing?(*) = true
end
Hooked11.new
class Hooked12
  def method_missing(name, *args) = "hooked12 #{name}"
  def respond_to_missing?(*) = true
end
Hooked12.new
class Hooked13
  def method_missing(name, *args) = "hooked13 #{name}"
  def respond_to_missing?(*) = true
end
Hooked13.new
class Hooked14
  def method_missing(name, *args) = "hooked14 #{name}"
  def respond_to_missing?(*) = true
end
Hooked14.new
class Hooked15
  def method_missing(name, *args) = "hooked15 #{name}"
  def respond_to_missing?(*) = true
end
Hooked15.new
class Hooked16
  def method_missing(name, *args) = "hooked16 #{name}"
  def respond_to_missing?(*) = true
end
Hooked16.new
class Proxy
  def initialize(source) = (@source = source)
  def method_missing(name, *args, &block) = @source.send(name, *args, &block)
end
class Event
  attr_reader :log
  def initialize(name, options = {}, &block)
    @log = []
    @options = options
    Proxy.new(self).instance_eval(&block) if block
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
