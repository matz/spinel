# `undef foo` and `undef_method :foo` of a name the class has no method of
# raise NameError, as with more than one name: in a class, a module, a
# singleton class, under `if`, and again after an earlier undef. A name the
# class reaches through a superclass, a mixin or Object is undefined
# without an error.

class K
  begin; undef foo; rescue NameError => e; p e.message; end
  begin; undef_method :foo; rescue NameError => e; p e.message; end
end

class K2; end
class << K2
  begin; undef foo; rescue NameError => e; p e.message; end
end

class K3
  if ARGV.empty?
    begin; undef foo; rescue NameError => e; p e.message; end
  end
end

class K4
  def foo = 1
  undef foo
  begin; undef foo; rescue NameError => e; p e.message; end
end

module M
  begin; undef foo; rescue NameError => e; p e.message; end
  def mo = 1
end

class Base
  def inherited_one = 1
end
class K5 < Base
  include M
  undef inherited_one
  undef mo
  undef to_s
  p method_defined?(:inherited_one), method_defined?(:mo), method_defined?(:to_s)
end

class K6 < K4
  begin; undef foo; rescue NameError => e; p e.message; end
end

