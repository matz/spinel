# a class read out of a collection, answered by a call or held in an instance variable reaches its own class-side method_missing
class Base
  def self.go(a, &b) = [:base, a, b&.call]
end
class Miss
  def self.method_missing(n, *a, &b) = [:ghost, name, n, a, b&.call]
  def self.respond_to_missing?(n, p = false) = true
end
class Kid < Miss; end
class None; end
def pick(i)
  puts "pick #{i}"
  [Base, Miss, Kid, None][i]
end
4.times do |i|
  p pick(i).go(i)
  p pick(i).go(i) { i * 2 }
rescue NoMethodError => e
  puts e.message
end
T = { a: Base, b: Miss }
p T[:a].go(1), T[:b].go(2), T.fetch(:b).go(3), [Base, Miss].last.go(4), (true && T[:b]).go(5)
class Box
  attr_reader :k
  def initialize(k) = @k = k
  def run(a) = @k.go(a)
  def each_run = [1, 2].map { |v| k.go(v) }
end
p Box.new(Base).run(6), Box.new(Miss).run(7), Box.new(Kid).each_run, Box.new(Miss).k.go(8)
p pick(1).go(pick(0).go(1)), pick(1).class, pick(2).name
