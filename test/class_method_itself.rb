# Explicit C.itself must infer and return the class method's type even when no
# instance method named `itself` exists anywhere in the program, while a
# compiler-synthesized identity wrapper (e.g. from class_eval) still returns C.

class C
  def self.itself = :custom
end

class Sub < C
end

x = C.itself
y = Sub.itself
k = C.class_eval { C }
ks = C.class_eval { Sub }

p [:direct, x, x.class]
p [:inherited, y, y.class]
p [:class_eval, k, k.class, ks, ks.class]
