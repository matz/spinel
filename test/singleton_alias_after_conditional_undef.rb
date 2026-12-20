# An alias on a singleton class after an undef_method that runs under a
# run-time condition: the alias finds the source only where the undef
# did not run.
class IO
  if ARGV.empty?
    class << self
      undef_method :open
    end
  end
end
p IO.respond_to?(:open)
begin
  class << IO
    alias new_open open
  end
  p :aliased
rescue NameError => e
  p e.name
end

class Foo
  def self.hi = 1
  if ARGV.empty?
    class << self
      undef_method :hi
    end
  end
end
begin
  class << Foo
    alias hey hi
  end
  p Foo.hey
rescue NameError => e
  p e.name
end
