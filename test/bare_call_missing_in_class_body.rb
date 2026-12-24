# A call of a method nothing defines, with a block or not, in a class body
# or a class_eval block, raises CRuby's NoMethodError where it runs.
def run
  yield
rescue NoMethodError => e
  p [e.message, e.name]
end
run do
  class Foo
    hy(1) { |q| q }
  end
end
run do
  class Foo
    hy 2
  end
end
run do
  Enumerable.module_eval do
    def half = self / 2
    hx { |q| q } if ARGV.empty?
    puts "not here"
  end
end
module Mo; end
run do
  Mo.module_eval { hw(4) }
end
p 1
