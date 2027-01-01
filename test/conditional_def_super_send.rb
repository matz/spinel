# The only call of Child#m comes through send. Its super can still miss.
class Base
  if !ARGV.empty?
    def m(x) = x
  end
end

class Child < Base
  def m(x)
    puts :entered_child
    super
  end
end

begin
  p Child.new.send(:m, 4)
rescue NoMethodError => error
  p error.name, :missing
end
