class Parent
  def call(*args, **kw)
    GC.start
    [args, kw, block_given? ? yield : nil]
  end
end

class Child < Parent
  def call(a, b = "default", c)
    a = a.upcase
    1.times { |a| return super }
  end
end

class Empty < Parent
  def call = super
end

class Rest < Parent
  def call(a, *rest, c, k:)
    rest.reverse!
    super
  end
end

p Child.new.call("a", "c") { :block }
p Child.new.call("x", "y", "z")
p Empty.new.call
p Rest.new.call(1, 2, 3, 4, k: 5)
