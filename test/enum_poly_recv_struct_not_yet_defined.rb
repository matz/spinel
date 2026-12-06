# A receiver known only at run time takes Enumerable's each_with_index
# behind a class test for each class that defines #each, a Struct class
# among them. That Struct is defined only under a condition that does not
# hold, so no instance of it exists: its test is false, not the NameError
# a read of its unset constant raises.
if ARGV[0] == "decl"
  Decl = Struct.new(:name)
  p Decl.new(1).to_a
end

module Checker
  class Writes
    def run(x)
      x.each_with_index { |v, i| puts "#{i}: #{v}" }
    end
  end
end

w = Checker::Writes.new
w.run(ARGV.size > 5 ? "s" : [1, 2])
w.run(ARGV.size > 5 ? 3 : { a: 1 })
