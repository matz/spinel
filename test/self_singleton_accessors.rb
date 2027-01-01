# `class << self; attr_accessor :x; end` in an instance method: the object that runs it has the accessors, and no other.
class Scanner
  def scan
    class << self
      attr_accessor :keys
      private :keys, :keys=
    end
    self.keys = [1, 2]
    class << self
      attr_accessor :start
    end
    self.start = 5
    a = start
    [3].each { |x| a += keys[1] * x }
    a
  end
end
class Sub < Scanner; end
p Scanner.new.scan, Sub.new.scan
s = Scanner.new
s.scan
p s.start, s.scan
begin
  s.keys
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
begin
  Scanner.new.start
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
