# A bare super in a method define_method or define_singleton_method makes from a block or a lambda raises
# RuntimeError where it runs, as CRuby cannot pass a block's arguments on implicitly; super() and defined?(super) do not.
class Base
  def m(x = 1) = x * 2
  def n = :base_n
  def k = :base_k
  def self.s = :base_s
end
class Sub < Base
  define_method(:m) { |x| super }
  define_method(:n) { [1].map { super }.first }
  define_method(:k) { super() }
  define_method(:j, -> { super })
  define_method(:e) { defined?(super) }
  define_singleton_method(:s) { super }
  def plain = [1].map { super rescue $!.class }
  [:a, :b].each { |nm| define_method(nm) { super } }
end
o = Sub.new
[-> { o.m(3) }, -> { o.n }, -> { o.k }, -> { o.j }, -> { o.e }, -> { Sub.s }, -> { o.plain }, -> { o.a }].each do |f|
  p f.call
rescue RuntimeError => e
  p [e.class, e.message]
rescue NoMethodError => e
  p [e.class]
end
