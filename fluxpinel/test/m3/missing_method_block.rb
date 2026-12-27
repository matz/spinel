# a call with a block to a method that the class of the program lacks raises
# NoMethodError, or runs method_missing, after a require

require "logger"
require "set"

class Plain; end
class Mixed
  include Logger::Severity
  include Comparable
end
class Sub < Logger; end
S = Struct.new(:a)
D = Data.define(:x)

[Plain.new, Mixed.new, Sub.new($stdout), S.new(1), D.new(1)].each do |o|
  begin
    o.nope(1) { 2 }
  rescue NoMethodError => e
    p e.message.sub(/0x\h+/, "0x")
  end
end

class Ghost
  def method_missing(name, *args, &blk) = blk ? [name, args, blk.call] : [name, args]
  def respond_to_missing?(*) = true
end
p Ghost.new.zork(1) { 3 }, Ghost.new.zork(1)
p Plain.new.public_send(:nope) { } rescue p $!.class

# a builtin receiver, after the require of a feature that the runtime has
require "rbconfig"
require "monitor"
module Bare; end
def miss
  p yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
miss { nil.map { 1 } }
miss { 5.nope(1) { 2 } }
miss { 1.5.each { 1 } }
miss { "a".each { 1 } }
miss { :a.each { 1 } }
miss { [1].nope { 1 } }
miss { { a: 1 }.nope { 1 } }
miss { (1..2).nope { 1 } }
miss { true.nope { 1 } }
miss { proc { }.nope { 1 } }
miss { $stdout.nope { 1 } }
miss { Bare.nope { 1 } }
miss { String.nope { 1 } }
miss { nil.public_send(:nope) { 1 } }

# nil, true and false take a singleton method in their class
miss { nil.define_singleton_method(:zz) { 1 } }
miss { nil.zz }
miss { true.define_singleton_method(:zy, proc { 2 }) }
miss { true.zy }
miss { 5.define_singleton_method(:zz) { 1 } }
miss { :a.define_singleton_method(:zz) { 1 } }

class NilClass
  def method_missing(name, *args, &blk) = name == :hop ? [name, args, blk&.call] : super
  def respond_to_missing?(name, all = false) = name == :hop || super
end
miss { nil.hop(1) { 7 } }
miss { nil.hip { 7 } }
p nil.respond_to?(:hop), nil.respond_to?(:hip)
