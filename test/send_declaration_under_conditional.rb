# A declaration sent by a literal name inside a conditional or a loop of a
# class body, or of an included hook spliced there: `send(:define_method,
# :m) { }` makes the method as it does as a statement of the body.
module S
  def self.included(base)
    i = 0
    while i < 1
      i += 1
      base.send(:define_method, :twice) { 6 }
    end
    if base
      base.send(:attr_accessor, :v)
    else
      base.send(:define_method, :never) { 0 }
    end
  end
end
class A
  include S
end
a = A.new
p a.twice
a.v = 3
p a.v
p a.respond_to?(:never)
class B
  if ARGV.empty?
    send(:define_method, :b) { :b }
  end
end
p B.new.b
