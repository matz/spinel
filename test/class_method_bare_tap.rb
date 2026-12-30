# A bare tap, yield_self or display in a class method runs on the class
class Conf
  class << self
    attr_accessor :host, :port
    def setup
      tap { |c| c.host = "h" }
    end
    def twice = tap { |k| p k }.tap { |k| p k.name }
  end
  def self.configure(&b) = tap(&b)
  def self.conf2
    tap do |k|
      yield k
    end
  end
  def self.show = display
  def self.ys = yield_self { |k| [k, self] }
  def self.nest = [1, 2].map { |i| tap { |k| print k, i, "\n" }; i }
  def self.ob
    "str".instance_eval { tap { |s| p s } }
    [3].instance_exec(4) { |x| tap { |s| p s, x } }
    self
  end
end
class Sub < Conf
end
module Mod
  def self.go = tap { |m| p m }
end
p Conf.setup.host
Conf.twice
Conf.configure { |c| c.port = 80 }
p Conf.port
Sub.conf2 { |c| c.port = 81 }
p Sub.port, Conf.port
Conf.show; puts
Sub.show; puts
p Conf.ys, Sub.ys, Sub.nest, Conf.ob
Mod.go
class Own
  def self.tap(x = 0) = [:own, x]
  def self.run = tap(3)
  def self.run0 = tap
end
class OwnSub < Own
  def self.r2 = tap(4)
end
p Own.run, Own.run0, OwnSub.r2
