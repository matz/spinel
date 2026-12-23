# A class header naming a builtin module (or a module header naming a
# builtin class) raises CRuby's TypeError where it stands; the lines
# before it run, and neither the class nor its body is made.
puts "before"
begin
  class Comparable
    def nope = 1
  end
rescue TypeError => e
  puts e.message
end

Foo = Comparable
begin
  class Foo
  end
rescue TypeError => e
  puts e.message
end

begin
  class Errno
  end
rescue TypeError => e
  puts e.message
end

begin
  class Kernel
    def greet = "hi"
  end
rescue TypeError => e
  puts e.message
end

module Shop
  begin
    class ::Comparable
    end
  rescue TypeError => e
    puts e.message
  end
end

begin
  Widget = Class.new do
    class Kernel
    end
  end
rescue TypeError => e
  puts e.message
end

begin
  module Monitor
  end
rescue TypeError => e
  puts e.message.lines.first
end

puts Comparable.class
puts Kernel.class
p Comparable.instance_methods(false).include?(:nope)
p respond_to?(:greet, true)
puts "after"
