# spinel: not-cruby -- CRuby opens the singleton class of the object the send hands on; Spinel raises NotImplementedError there
# A method only a send of a computed name calls, whose body opens the
# singleton class of its parameter: the program builds, and a send that does
# reach the method raises NotImplementedError at the statement, where it runs.
module H
  def self.helper(base)
    puts "helper runs"
    class << base
      attr_accessor :tags
      def x = 1
    end
    puts "not reached"
  end
end
class C
  def hi(x) = :hi
end
class Call
  def initialize(m) = @m = m
  def make = lambda { |target, value| target.send(@m, target) }
end
p Call.new([:h, :i].join.to_sym).make.call(C.new, 1)
begin
  Call.new([:hel, :per].join.to_sym).make.call(H, 1)
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
