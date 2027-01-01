class Tree
  def initialize(limit)
    @limit = limit
  end

  def visit(n)
    if n < @limit
      (visit(n + 1) + visit(n + 2))
    else
      1
    end
  end

  def values(flag)
    [self.class, flag ? true : false, nil, 1.5, -42, 2**90, 123456789012345678901234567890]
  end
end

tree = Tree.new(10)
p tree.visit(0), tree.values(true), tree.values(nil)
