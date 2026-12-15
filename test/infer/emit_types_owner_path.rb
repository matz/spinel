# --emit-types names a class by its Ruby path in a def's `owner` and a
# call's `callee`: `A::Item` and `B::Item`, whose shared leaf the compiler
# keys apart, and `A::Box`, whose leaf no other class has. The emit-types
# leg of infer-test reads this.
module A
  class Item
    def v = 1
  end
  class Box
    def n = 2
  end
end
module B
  class Item
    def v = "b"
  end
end
p A::Item.new.v
p B::Item.new.v
p A::Box.new.n
