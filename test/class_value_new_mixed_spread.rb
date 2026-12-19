class Entries < Hash
end

class Sealed < Hash
  private_class_method :new
end

def items(n)
  p :splat
  [n]
end

def capacity
  p :keyword
  3
end

def no_block
  p :block
  nil
end

def build(k)
  k.new(*items(7), capacity: capacity, &no_block)
end

[Hash, Entries, Sealed].each do |k|
  begin
    h = build(k)
    p h.class, h.default
  rescue NoMethodError => e
    p e.name
  end
end

def change(values)
  values.clear
  {capacity: 2}
end

def mixed(k, args)
  k.new(*args, capacity: 1, **change(args))
end
args = [9]
p mixed(Entries, args).default
p args

def with_block(k, args, &block)
  k.new(*args, capacity: 1, &block)
end
p with_block(Entries, []) { |h, key| h[key] = key * 2 }[4]
