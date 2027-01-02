# A rewrite of one node or statement also applies to the code an included
# hook puts into a class, as text or as a block.
Encoding.default_internal = "UTF-8"

module M; def who = :m; end
module N; def who = :n; end
module Hi; def hi = :hi; end

module FromText
  def self.included(base)
    base.class_eval <<~'RUBY'
      attr :flagged, true
      attr :plain, false
      COUNT = 1
      p(COUNT += 1)
      include(ARGV.empty? ? M : N)
      self.extend Hi
      memo def noted; 1; end
      define_method(:one_more) { it + 1 }
      define_method(:twice) { _1 * 2 }
      def trace
        before = $@
        begin
          raise "a"
        rescue
          [before, $@.class, $@.empty?]
        end
      end
      def sent = defined?(self.public_send(:missing_for_defined_test))
      def internal = Encoding.default_internal
      def halves = [1, 2, 3].partition { |x| x.even? }
    RUBY
  end
end

module FromBlock
  def self.included(base)
    base.class_eval do
      attr :flagged, true
      # The later local-scope row must see the rewritten condition.
      choose_n = ARGV.empty?
      include(choose_n ? N : M)
      self.extend Hi
      define_method(:one_more) { it + 1 }
    end
  end
end

class A
  def self.memo(name) = p(name)
  include FromText
end

class B
  include FromBlock
end

a = A.new
a.flagged = 3
p a.flagged, a.plain, a.respond_to?(:plain=)
p A::COUNT, a.who, A.hi, a.noted
p a.one_more(1), a.twice(4)
p a.trace, a.sent, a.internal
p a.halves

b = B.new
b.flagged = 4
p b.flagged, b.who, B.hi, b.one_more(5)
