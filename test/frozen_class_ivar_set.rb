# A frozen class or module raises FrozenError for a class-level instance
# variable write (instance_variable_set, a class method's @a = 1, a
# singleton attr_writer) and a class variable write; an unfrozen one does not.

def t
  yield
rescue => e
  [e.class, e.message]
end

class K
  @@v = 0
  def self.set = (@a = 1)
  def self.set_stmt
    @b = 2
    :done
  end
  def self.bump
    @n ||= 0
    @n += 1
  end
  def self.cv = (@@v = 5)
  def self.cv_stmt
    @@v = 6
    :done
  end
  class << self
    attr_writer :w
    def sing = (@s = 2)
  end
end

class U
  @@v = 0
  def self.set = (@a = 1)
  def self.cv = (@@v = 5)
  class << self
    attr_writer :w
  end
end

module Mo
  def self.set = (@m = 1)
end

p K.frozen?, Mo.frozen?
p t { K.set }, t { K.bump }, t { Mo.set }
K.freeze
Mo.freeze
p K.frozen?, Mo.frozen?, U.frozen?
p t { K.instance_variable_set(:@a, 1) }
p t { Mo.instance_variable_set(:@b, 1) }
p t { K.set }
p t { K.set_stmt }
p t { K.bump }
p t { K.sing }
p t { K.w = 1 }
p t { K.cv }
p t { K.cv_stmt }
p t { K.class_variable_set(:@@v, 1) }
p t { Mo.set }
p t { K.instance_variable_get(:@a) }
p t { U.set }, t { U.cv }, t { U.w = 4 }, t { U.instance_variable_set(:@z, 3) }, t { U.class_variable_set(:@@v, 9) }
p U.instance_variable_get(:@a), U.instance_variable_get(:@z)
