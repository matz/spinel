# A send of a computed name on self takes no arm for a class method of the
# name: a macro that defines methods stays a macro beside a to_h that reads
# them by name.
module Options
  def self.included(b) = b.extend(Macros)
  module Macros
    def opt(name, default: nil)
      opts[name] = default
      define_method(name) { default }
    end
    def opts = (@opts ||= {})
  end
  def to_h = self.class.opts.keys.to_h { |k| [k, public_send(k)] }
end
class Server
  include Options
  opt :port, default: 80
  opt :host
end
p Server.new.to_h, Server.opts

# ...where no name takes the count, the send raises as it runs
class Own
  def self.zero = :cls
  def zero(a) = a
  def me(k) = public_send(k)
  def klass(k) = self.class.send(k)
end
p Own.new.klass(:zero), Own.new.zero(1)
begin
  Own.new.me(:zero)
rescue ArgumentError => e
  puts e.message
end
class OnlyClass
  def self.one = :cls
  def me(k) = public_send(k)
end
begin
  OnlyClass.new.me(:one)
rescue NoMethodError => e
  puts e.message
end

# a module's methods may run on a class that extends it, whose own a takes
# the count where the instances' does not
module Calls
  def go(ks) = ks.map { |k| send(k) }
end
class Both
  extend Calls
  include Calls
  def self.a = :class_a
  def a(x) = x
  def self.b = :class_b
  def b = :b
end
p Both.go([:a, :b]), Both.new.go([:b])
