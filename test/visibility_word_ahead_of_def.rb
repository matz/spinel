# A visibility word that names a method only a later statement defines raises NameError where it runs, and leaves the
# method as its def makes it
class A
  def a = 1
  begin
    private :a, :late, :b
  rescue NameError => e
    p e.message
  end
  def late = 2
  def b = 3
end
p((A.new.a rescue :private), A.new.late, A.new.b)

class B; end
2.times do
  class B; private_class_method :late; end
rescue NameError => e
  p e.message
end
class B
  begin
    class << self; private :late; end
  rescue NameError => e
    p e.message
  end
  begin
    public_class_method :late
  rescue NameError => e
    p e.message
  end
  def self.late = 4
end
p B.late

module M
  begin
    protected :late
  rescue NameError => e
    p e.message
  end
  attr_reader :late
end
class C; include M; end
p C.new.late

# the class body ends there
begin
  class D
    private :late
    def late = 1
    X = 1
  end
rescue NameError => e
  p e.message
end
p D.new.respond_to?(:late, true), defined?(D::X)

# a method the class has by the time of the word: an ancestor's, a mixin's, an earlier def
def main_late = 0
module N; def mixed = 1; end
class P; def up = 1; end
class E < P
  include N if ARGV.empty?
  def self.make = define_method(:made) { 1 }
  make
  private :up, :mixed, :made
  private :main_late
end
class E
  def main_late = 5
  def up = 6
end
p((E.new.mixed rescue :private), (E.new.made rescue :private), E.new.up)
