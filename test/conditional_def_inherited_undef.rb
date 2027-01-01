# A skipped local definition exposes the inherited method until undef runs.
class Base
  if ARGV.empty?
    def m = :base
  end
end

class Child < Base
  unless ARGV.empty?
    def m = :child
  end
end

def read
  p Child.method_defined?(:m), Child.method_defined?(:m, false)
  p Child.new.respond_to?(:m), Child.instance_methods.include?(:m)
end

read
class Child
  if ARGV.empty?
    undef_method :m
  end
end
read
