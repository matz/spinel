# first, take, include?, member? and find_index of a program's Enumerable run
# its each only as far as they read it when the name comes from a send of a
# computed name or a Method, as they do when the call is written out. No such
# call is written out here: one gave the sends the walk that stops.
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

def show(label)
  r = begin
    yield
  rescue => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end

def bare(t, m) = t.__send__(m)
def sent(t, m, *a) = t.__send__(m, *a)
def pub(t, m, *a) = t.public_send(m, *a)
def meth(t, m, *a) = t.method(m).call(*a)

def targets = [[3, 4, 5], Few.new, Forever.new]

def seen(t) = t.is_a?(Few) ? t.log.dup : nil

targets.each { |t| show("bare first") { [bare(t, :first), seen(t)] } }

[[:first, []], [:first, [2]], [:take, [2]], [:include?, [2]], [:member?, [3]], [:find_index, [2]]].each do |m, a|
  targets.each { |t| show("send #{m} #{a}") { [sent(t, m, *a), seen(t)] } }
  targets.each { |t| show("public_send #{m} #{a}") { [pub(t, m.to_s, *a), seen(t)] } }
  targets.each { |t| show("method #{m} #{a}") { [meth(t, m, *a), seen(t)] } }
end
