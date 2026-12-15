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
