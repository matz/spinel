# What a class macro keeps in a local, or stores into a table of its class, and what the methods it defines read

# a lambda in a local
module B2
  class K
    def self.f(name, k)
      conv = ->(v) { v * k }
      define_method(name) { conv.call(4) }
    end
    f :c, 2
    f :d, 3
  end
  p K.new.c, K.new.d
end

# the block parameter or a lambda
module B3
  class K
    def self.f(name, &conv)
      conv ||= ->(v) { v * 2 }
      define_method(name) { conv.call(4) }
    end
    f :c
    f :d
  end
  p K.new.c, K.new.d
end

# the same, with a block
module B4
  class K
    def self.f(name, &conv)
      conv ||= ->(v) { v * 2 }
      define_method(name) { conv.call(4) }
    end
    f(:d) { |v| v + 1 }
  end
  p K.new.d
end

# only where no block came
module B5
  class K
    def self.f(name, &conv)
      conv = ->(v) { v * 2 } unless conv
      define_method(name) { conv.call(4) }
    end
    f :c
  end
  p K.new.c
end

# a lambda returns to its caller
module B7
  class K
    def self.mk(*names)
      c = lambda { |v| return v + 1 }
      define_method(:a) { c.call(1) + 1 }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a
end

# self in a proc is the class
module B8
  class K
    def self.mk(*names)
      c = proc { self }
      define_method(:a) { c.call }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a
end

# a proc read in a loop
module B9
  class K
    def self.mk(*names)
      c = proc { |v| [v, name] }
      names.each { |n| define_method(n) { c.call(n) } }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a
end

# an Array the lambda answers is the one the methods share
module B10
  class K
    def self.mk(*names)
      c = -> { names }
      define_method(:a) { c.call << :k }
      define_method(:b) { c.call }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a, K.new.b
end

# a local the lambda writes
module B11
  class K
    def self.mk(*names)
      n = 0
      c = -> { n += 1 }
      define_method(:a) { c.call }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a, K.new.a
end

# one lambda under two names
module B12
  class K
    def self.mk(*names)
      c = ->(v) { v.to_s }
      d = c
      define_method(:a) { [c.equal?(d), d.call(3)] }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a
end

# a lambda the class keeps too
module B13
  class K
    def self.mk(*names)
      c = ->(v) { v }
      @cs = c
      define_method(:a) { c.call(1) }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a, K.instance_variable_get(:@cs).call(2)
end

# a lambda a branch did not make
module B14
  class K
    def self.mk(*names)
      c = ->(v) { v } if names.size > 5
      define_method(:a) { c ? c.call(1) : :none }
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a
end

# a lambda as a body
module B15
  class K
    def self.mk(*names)
      c = ->(v) { v + 1 }
      define_method(:a) { |x| c.call(x) }
      define_method(:b, &c)
    end
    mk :a, :b
  end
  p K.instance_methods(false).sort
  p K.new.a(1), K.new.b(2)
end

# self of an inherited macro
module B16
  class B
    def self.mk(n, &blk)
      blk ||= -> { name }
      define_method(n) { blk.call }
    end
  end
  class C < B; mk :a; end
  class D < B; mk :a; mk(:b) { 3 }; end
  p C.new.a, D.new.a, D.new.b
end

# a default stored by a plain store
module B17
  class K
    def self.st(name, to: [])
      tr[name] = to
      to.each { |t| define_method("to_#{t}") { t } }
    end
    def self.tr = (@tr ||= {})
    st :idle, to: [:run]
  end
  p K.new.respond_to?(:to_run), K.tr
end

# Kernel#Array of a scalar
module B21
  class K
    def self.st(name, to: [])
      tr[name] = Array(to)
      define_method("to_#{to}") { 1 }
    end
    def self.tr = (@tr ||= {})
    st :idle, to: :run
  end
  p K.new.to_run
end
