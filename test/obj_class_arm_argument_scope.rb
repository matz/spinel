# spinel: gc-stress
# Only the selected class method binds its defaults and checks arity.
def mark(i)
  p i
  [i]
end

class Base
  def self.pick(n = mark(1), m = mark(2)) = n + m
  def self.take(n) = n + 1
  def pick = self.class.pick
  def take = self.class.take(5)
end

class Child < Base
  def self.pick(n = mark(3), m = mark(4)) = m + n
  def self.take = 9
end

p Base.new.pick
p Child.new.pick
p Base.new.take
begin
  Child.new.take
rescue ArgumentError
  puts "arity"
end

module Config
  class << self
    attr_accessor :adapter
  end
end

def run = Config.adapter.pick
Config.adapter = Base
p run
Config.adapter = Child
p run
