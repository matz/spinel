# Builtin operator redefinitions via `class Object; class Builtin` and
# `extend` modules with `class << self; def extended(base)` hooks.

class Object
  class Integer
    def +(other) = 42
  end
end

module ExtSub
  class << self
    def extended(base)
      base.class_eval do
        def -(other) = 99
      end
    end
  end
end

class Integer
  extend ExtSub
end

x = 1; x += 2; p x
y = 10; y -= 3; p y
