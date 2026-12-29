# A send on a value that may be a class: the class's own method or accessor of the name answers ahead of a
# top-level def, which answers for a class without one and for every other value
class Base
  class << self
    attr_accessor :rank
    def pair(a) = [name, a]
  end
  def settings = self.class
end
class Other; end
class App < Base; end
def pair(a) = [:top, a]
def rank = :top
def only(a) = [:only, a]
Base.rank = 4
App.rank = 5
[[Base, 1], [App, 2], [Other, 3], [7, 4], ["s", 5], [Base.new, 6], [nil, 7]].each do |s, i|
  p s.send(:pair, i), s.send(:only, i), s.send(:rank)
end
s = [Base.new, App.new][ARGV.size].settings
p s.send(:pair, 1), s.send(:rank), s.send(:only, 2)

def nm(s) = (ARGV[0] || s).to_sym
def ask(s, n, i) = s.send(nm(n), i)
[Base, App, Other, 7, nil].each { |s| p ask(s, "pair", 8), ask(s, "only", 9) }
