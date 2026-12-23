# A class or module header the earlier definition of its name cannot be
# reopened by raises CRuby's TypeError where it stands; the lines before
# it run, and the header's body is not run.
puts "before"
class Thing
end
begin
  module Thing
    def self.hi = "hi"
  end
rescue TypeError => e
  puts e.message
end
p Thing.class

A = 1
begin
  class A
    def self.hi = "hi"
  end
rescue TypeError => e
  puts e.message
end
p A

B = "b"
begin
  module B
  end
rescue TypeError => e
  puts e.message
end

class Base1
end
class Base2
end
class Kid < Base1
end
begin
  class Kid < Base2
    def extra = 1
  end
rescue TypeError => e
  puts e.message
end
p Kid.superclass
p Kid.new.respond_to?(:extra)
puts "after"
