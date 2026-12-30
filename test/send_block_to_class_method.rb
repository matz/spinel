# A `&blk` handed on to a class known only at run time, where the class method
# takes no block: it is left unused, as CRuby leaves it. (The send raised
# NoMethodError, the call written out was refused.)
class Sub
  def self.zed = "zed!"
  def self.one(x) = [:one, x]
  def self.opt(x = 5) = x
  def self.all(*a, k: 0) = [a, k]
end

class Two
  def self.zed = 2
end

def pass(target, name, *args, **opts, &blk) = target.send(name, *args, **opts, &blk)
def plain(target, name, &blk) = target.public_send(name, &blk)
def direct(target, &blk) = target.zed(&blk)
def given(target, pr) = target.opt(&pr)

p plain(Sub, :zed), plain(Two, :zed), plain(Sub, :opt)
p plain(Sub, :zed) { raise "not run" }
p pass(Sub, :zed), pass(Sub, :one, 1), pass(Sub, :all, 1, 2, k: 3)
p direct(Sub), direct(Two) { raise "not run" }
p given(Sub, proc { raise "not run" })

# A proxy around a class.
class Proxy
  def initialize(target) = @target = target
  def method_missing(name, *args, &blk) = @target.__send__(name, *args, &blk)
  def respond_to_missing?(*) = true
end

p Proxy.new(Sub).zed, Proxy.new(Two).zed

# Where one that may be called takes the block, it gets it: a class method, an
# alias of one, and an instance method where the value may be an object too.
class Run
  def self.made = yield
  def self.first_of = yield(1)
  class << self
    alias second_of first_of
  end
end

class Still
  def self.made = :still
  def self.second_of = :still
  def self.size_of = 0
end

class Thing
  def size_of = yield
end

def made(target, &blk) = target.made(&blk)
def second(target, &blk) = target.second_of(&blk)
def size(target, &blk) = target.size_of(&blk)

p made(Run) { 8 }, made(Still) { 8 }
p second(Run) { |x| x + 1 }, second(Still)
p size(Still), size(Thing.new) { 3 }

begin
  direct(Run)
rescue NoMethodError => e
  puts e.message
end
