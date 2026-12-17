class Series
  include Enumerable
  def fold
    reduce()
  rescue NameError => e
    p e.class, e.name, e.receiver.equal?(self), e.args
  rescue ArgumentError => e
    p e.message
  end
  def bad
    self.reduce(1)
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  rescue TypeError => e
    p e.message
  end
  def head
    first
  rescue NameError => e
    p e.class, e.name, e.receiver.equal?(self)
  end
  def matches
    count((p :argument; ["x", 4].map { |a| a.to_s }.join), &(p :block; nil))
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end
end
class Bag < Series
end
class Box < Bag
end
s = Series.new
b = Box.new
s.bad
s.head
b.fold
b.matches
class Bag
  undef_method :reduce, :count
end
b.fold
b.matches
s.fold
class Series
  undef :first
  undef_method :reduce
end
s.fold
s.bad
s.head
b.head

# A copied Enumerable body must still look up the outer name on self.
class Series
  def size_by
    self.count { true }
  rescue NoMethodError => e
    p e.name, e.args
  end
end
s.size_by
b.size_by

# Prepends only take precedence once they run.
class Front < Series
  undef_method :count
  Front.new.size_by
  prepend Enumerable
end
Front.new.size_by

module Tools
  include Enumerable
end
class Wrapped < Series
  prepend Tools
  undef_method :count
end
Wrapped.new.size_by
module Tools
  undef_method :count
end
Wrapped.new.size_by
