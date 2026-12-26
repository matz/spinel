# A visibility word names a method that only a method's body defines, and that
# body has not run where the word stands: no method answers the name yet, so the
# word raises NameError for it, not for a later name, and changes nothing.

# 1: the definer is never called; the later name is missing too
class A
  def self.mk(f)
    A.class_eval { def zz = :zz } if f
  end
end
class A
  begin
    private :zz, :tail
  rescue NameError => e
    p e.message
  end
end

# 2: the only name
class B
  def self.mk = B.class_eval { def zz = :zz }
  begin
    protected :zz
    puts "no error"
  rescue NameError => e
    p e.message
  end
end

# 3: the later name is a method, and stays public
class C
  def self.mk(f)
    C.class_eval { def zz = :zz } if f
  end
  def tail = :tail
  begin
    private :zz, :tail
  rescue NameError => e
    p e.message
  end
end
p C.new.tail

# 4: the definer runs after the word
class D
  def self.mk = D.class_eval { def zz = :zz }
  def head = :head
  begin
    private :head, :zz
  rescue NameError => e
    p e.message
  end
end
D.mk
p D.new.zz
p((D.new.head rescue $!.class))

# 5: the definer ran before the word: the later name is the missing one
class E
  def self.mk = E.class_eval { def zz = :zz }
end
E.mk
class E
  begin
    private :zz, :tail
  rescue NameError => e
    p e.message
  end
end
p((E.new.zz rescue $!.class))

# 6: a module, and an Array of names
module M
  def self.mk(f)
    M.module_eval { def zz = :zz } if f
  end
  begin
    private [:zz, :tail]
  rescue NameError => e
    p e.message
  end
end

# 7: a superclass's method body makes the name
class F
  def self.mk = F.class_eval { def zz = :zz }
end
class G < F
  begin
    private :zz
    puts "no error"
  rescue NameError => e
    p e.message
  end
end
F.mk
p G.new.zz

# 8: a plain def in an instance method that never runs, before the word
class H
  def make
    def zz = :zz
  end
  begin
    public :zz, :tail
  rescue NameError => e
    p e.message
  end
end
