# spinel: not-cruby -- CRuby mixes M into the class the send hands on; Spinel raises NotImplementedError at the mixin
# A method only a send of a computed name calls, whose body mixes a module
# into its parameter: the program builds, and a send that does reach the
# method raises NotImplementedError at the mixin, where it runs.
# NotImplementedError is a ScriptError.
module M
  def m = :m
end
module H
  def self.helper(base)
    puts "helper runs"
    base.extend M
    puts "not reached"
  end
end
class C
  def hi(x) = :hi
end

class Call
  def initialize(m) = @m = m
  def make
    lambda do |target, value|
      target.send(@m, target)
    end
  end
end

p Call.new([:h, :i].join.to_sym).make.call(C.new, 1)
begin
  Call.new([:hel, :per].join.to_sym).make.call(H, 1)
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
