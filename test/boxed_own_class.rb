class K
  def class
    :kclass
  end
end

class Sub < K
end

class AttrCls
  attr_reader :class
  def initialize
    @class = "attr_class"
  end
end

class Plain
end

# Direct repro shape
o0 = [K.new, "s"][ARGV.size]
p o0.class

[K.new, Sub.new, AttrCls.new, Plain.new, "s", 42, nil].each do |o|
  p o.class
end

# method_missing still names the real class via builtin Kernel#class
class WithMM
  def class
    :fake_class
  end
  def method_missing(n, *a)
    super
  end
end
begin
  WithMM.new.nope
rescue NoMethodError => e
  p e.message
end
