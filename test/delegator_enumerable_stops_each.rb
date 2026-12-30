# first, take and include? through an object that hands its calls
# to a program's Enumerable (a method_missing, a SimpleDelegator) run its each
# only as far as they read it
require "delegate"

class Few
  include Enumerable
  attr_reader :log
  def initialize = @log = []
  def each
    n = 0
    while n < 6
      n += 1
      @log << n
      yield n
    end
    self
  end
end

class Forever
  include Enumerable
  def each
    n = 0
    loop do
      n += 1
      raise "read too far" if n > 50
      yield n
    end
  end
end

class Proxy
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, priv = false) = true
end

class List < SimpleDelegator; end

def show(label)
  r = begin
    yield
  rescue => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end

def targets = [[3, 4, 5], Few.new, Forever.new]

def seen(t) = t.is_a?(Few) ? t.log.dup : nil

targets.each { |t| show("proxy first") { [Proxy.new(t).first, seen(t)] } }
targets.each { |t| show("proxy take") { [Proxy.new(t).take(2), seen(t)] } }
targets.each { |t| show("proxy include?") { [Proxy.new(t).include?(4), seen(t)] } }
targets.each { |t| show("delegator first") { [List.new(t).first(3), seen(t)] } }
