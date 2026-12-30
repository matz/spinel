# A reopened inspect that answers no String prints its answer's to_s.
class NilClass
  def inspect
  end
end
m = nil
p m
p nil
p [nil]
puts m.inspect.nil?
x = [nil, 1][ARGV.size]
p x
p [x, 2]
p({ a: nil })
puts "#{m}|#{nil.inspect}|"
S = Struct.new(:a)
p S.new(nil)
class O; def initialize = @a = nil; end
puts O.new.inspect.sub(/0x\h+/, "")
p m, 1
