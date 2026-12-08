# A class or module body opened in a rescued begin runs whole only if
# nothing in it raises: a raise there the rescue takes skips the rest of
# the body, so a def after it never ran. A def ahead of the raise did.

begin
  class E
    def before = :before
    raise "stop" if [1].size > 0
    def m = :bad
  end
rescue
end
p E.new.before
p((E.new.m rescue $!.class))
p E.method_defined?(:m)
p E.new.respond_to?(:m)
p E.instance_methods(false).sort

begin
  class S
    raise "stop" if [1].size > 0
    def self.k = :bad
  end
rescue
end
p((S.k rescue $!.class))

class F; def g = 1; end
begin
  class F
    raise "stop" if [1].size > 0
    def g = 2
  end
rescue
end
p F.new.g

module M; end
begin
  module M
    raise "stop" if [1].size > 0
    def self.h = :bad
  end
rescue
end
p((M.h rescue $!.class))

# nothing raises: the body runs whole
begin
  class G
    raise "stop" if [1].size > 1
    def m = :ok
  end
rescue
end
p G.new.m

# the class statement itself after one that may raise: its body's own raise
# still skips the rest of it (a name of its own: a name several classes
# define is dispatched on what the run time holds)
begin
  raise "a" if [1].size > 1
  class K
    raise "b" if [1].size > 0
    def km = :bad
  end
rescue
end
p((K.new.km rescue $!.class))
p K.method_defined?(:km)

# a def in a statement nested in the body past the raise, a begin or
# parentheses, is skipped with it
begin
  raise "a" if [1].size > 1
  class N
    raise "b" if [1].size > 0
    begin
      def in_begin = :bad
    end
    (def in_parens = :bad)
    begin
      begin
        def in_two = :bad
      end
    ensure
      1
    end
  end
rescue
end
p((N.new.in_begin rescue $!.class), (N.new.in_parens rescue $!.class), (N.new.in_two rescue $!.class))
p N.method_defined?(:in_begin)

begin
  raise "a" if [1].size > 1
  class W
    begin
      def whole = :ok
    end
  end
rescue
end
p W.new.whole, W.method_defined?(:whole)
