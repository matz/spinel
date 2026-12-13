# A splat call written ahead of the classes' parents being linked
# (a delete forwarded with its block) asks which classes descend from
# its receiver's class; that early answer must not stick, or a subclass's
# override is never dispatched to.
class Store
  def delete(*keys, &block)
    table.delete(*keys, &block)
  end

  def table
    @table ||= { a: 1, b: 2 }
  end
end

class Base
  def show
    kind
  end

  def kind
    "base"
  end
end

class Sub < Base
  def kind
    "sub"
  end
end

s = Store.new
p s.delete(:a)
p s.delete(:z) { |k| "no #{k}" }
puts Base.new.show
puts Sub.new.show
