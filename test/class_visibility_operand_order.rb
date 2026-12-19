module Tables
  Lookup = Hash
end

class Hash
  private_class_method :new
end

def args
  p :args
  [1, 2, 3]
end

def block_arg
  p :block
  nil
end

begin
  Tables::Lookup.new(*args, capacity: p(4))
rescue NoMethodError => error
  p error.name
end

class Factory
  def self.build(...) = :built
  private_class_method :build
end
begin
  Factory.build(p(1), value: p(2), &block_arg)
rescue NoMethodError => error
  p error.name
end
