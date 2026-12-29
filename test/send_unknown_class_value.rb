# A send by a run-time name to a class no node names, what a method answers with self.class: its class methods,
# accessors, Class's own methods, and the misses
class Base
  class << self
    attr_accessor :rank
    def pair(a, b = 2, k: 0) = [name, a, b, k]
    private def hidden = "hidden"
  end
  def inst = "instance"
  def settings = self.class
end
class App < Base
  def self.pair(*) = [:app, super]
end
def nm(s) = (ARGV[0] || s).to_sym
def ask(o, n)
  s = o.settings
  s.send(nm(n))
rescue NoMethodError, ArgumentError => e
  "#{e.class}: #{e.message}"
end
def ask_public(o, n)
  s = o.settings
  s.public_send(nm(n))
rescue NoMethodError => e
  "#{e.class}: #{e.message.sub("private method 'hidden' called", "hidden")}"
end
def set(o, n, v)
  s = o.settings
  s.send(nm(n), v)
end
def two(o, n)
  s = o.settings
  s.send(nm(n), 1, k: 5)
end
def list(o, n)
  s = o.settings
  s.send(nm(n), false)
end
Base.rank = 1
[Base.new, App.new].each do |o|
  %w[rank name superclass hidden inst pair].each { |n| p ask(o, n) }
  p ask_public(o, "hidden"), ask_public(o, "rank")
  p set(o, "rank=", 9), o.settings.rank
  p two(o, "pair"), list(o, "instance_methods").sort
end
