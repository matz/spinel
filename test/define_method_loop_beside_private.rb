# a bare `private` in a branch that does not run leaves the loop's methods public
class C
  if ARGV.size == 1
    private
    %i[j k].each { |n| define_method(n) { :y } }
  else
    %i[j k].each { |n| define_method(n) { :no } }
  end
end
p C.new.j, C.new.respond_to?(:k)

# a visibility argument which is not the loop variable may name another branch's method
class D
  def b = :y
  private :b
  if ARGV.size >= 0
    %i[a].each { |ignored| private(*[:b]) }
  end
  if ARGV.size == 1
    %i[b].each { |n| define_method(n) { :no } }
  end
end
p((D.new.b rescue $!.class))

# a private method ahead of the branch stays private: the class may set the name's visibility
class E
  def b = :y
  private :b
  if ARGV.size == 1
    %i[b].each { |n| define_method(n) { :no } }
  end
end
class F
  private def b = :y
  if ARGV.size == 1
    %i[b].each { |n| define_method(n) { :no } }
  end
end
class G
  def b = :y
  private :b
  if ARGV.size == 0
    %i[b].each { |n| define_method(n) { :no } }
  end
  %w[b].each { |n| private(n.to_sym) }
end
class H
  def b = :y
  if ARGV.size == 1
    %i[b].each { |n| define_method(n) { :no } }
  end
end
class H
  private :b
end
p((E.new.b rescue $!.class), (F.new.b rescue $!.class))
p((G.new.b rescue $!.class), (H.new.b rescue $!.class))

# a named `private` in the branch that runs, where the other branch does not define the name
class Named
  if ARGV.size == 0
    %i[a b].each { |n| define_method(n) { :y } }
    private :b
  else
    %i[c d].each { |n| define_method(n) { :no } }
  end
end
p((Named.new.b rescue $!.class), Named.new.a)

# behind the `if`
class Behind
  if ARGV.size == 0
    %i[a b].each { |n| define_method(n) { :y } }
  end
  private :b
end
p((Behind.new.b rescue $!.class), Behind.new.a)

# a `private` sent or in a `begin`, where no other branch defines the name
class Sent
  if ARGV.size == 0
    %i[a b].each { |n| define_method(n) { :y } }
    self.send(:private, :b)
    begin
      private :a
    end
  end
end
p((Sent.new.a rescue $!.class), (Sent.new.b rescue $!.class))
