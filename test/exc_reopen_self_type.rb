# a method of a reopened builtin exception class builds where an exception class of the program's reaches it
module Hi; def hi = helper; end
module Pre; def pre = helper; end
class StandardError
  def helper = :base
  def method_missing(n, *a) = super
end
class A < StandardError; include Hi; end
class B < StandardError; prepend Pre; end
class C < StandardError; end
class C; def helper = :c; end
class C; def go = helper; end
class D < StandardError
  if ARGV.size == 0
    def helper = :d
  end
  def go = helper
end
p A.new.hi, B.new.pre, C.new.go, D.new.go
p((D.new.zz rescue $!.class))
p((RuntimeError.new("x").zz rescue $!.class))
