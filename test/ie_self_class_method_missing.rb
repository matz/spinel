# `self.class.m` in a block an instance_eval or instance_exec runs on an object whose class has no class method m,
# where another class of the program has one: the NoMethodError is the run's, and a block never run raises none.
class Cfg
  attr_accessor :locked
end
class Row
  def self.flow(name = :default)
    @flow ||= Cfg.new
  end
  def self.pick(a, b: 0) = a + b
end
class Proxy
  def initialize(source) = @source = source
  def tag = :proxy
end
class Base
  def run(&block) = Proxy.new(self).instance_eval(&block)
  def run_with(v, &block) = Proxy.new(self).instance_exec(v, &block)

  def setup(name)
    run do
      if self.class.flow("#{name}".to_sym).locked
        :locked
      else
        :open
      end
    end
  end

  def value(name)
    run { x = self.class.flow(name); x }
  end

  def bare(name)
    run do
      self.class.flow(name)
      :after
    end
  end

  def keywords
    run_with(2) { |v| self.class.pick(v, b: 1) + 1 }
  end

  def own = run { [self.class.name, self.class.new(nil).tag, tag] }
end

def try
  p yield
rescue NoMethodError => e
  puts e.message
  p e.name
end

b = Base.new
p b.own
if ARGV.size > 3
  b.setup(:default)
end
try { b.setup(:default) }
try { b.value(:x) }
try { b.bare(:x) }
try { b.keywords }
p Row.flow.locked
p Row.pick(1, b: 2)
