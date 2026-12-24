# A loop of define_method over a literal Array defines where it stands: code ahead of it does not see its methods.
class Base
  def p1 = 0
end

class C < Base
  p new.p1
  p method_defined?(:p2)
  def self.method_added(n)
    puts "added #{n}"
  end
  [:p1, :p2].each { |n| define_method(n) { 1 } }
  p new.p1, method_defined?(:p2)
  p instance_methods(false).size
  [:p1, :p3].each { |n| define_method(n) { 2 } }
  p new.p1, instance_methods(false).size
end
p C.new.p1, C.new.p3

# the copies stand one block out: a local of the class body is still read
class Each
  pre = "p"
  count = 0
  %w[a b].each { |n| define_method("m_#{n}") { "#{pre}#{n}#{count += 1}" } }
  p new.m_a, new.m_b, count
end

class Hidden
  private
  [:a].each { |n| define_method(n) { n } }
  public
  def t = a
end
p Hidden.new.t
begin
  Hidden.new.a
rescue NoMethodError
  puts "private"
end

class Kw
  [:k].each { |n| define_method(n) { |v: 2| [n, v] } }
end
p Kw.new.k, Kw.new.k(v: 5)
