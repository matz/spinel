# An undef of an inherited to_str (or to_int) that a class body under an
# `if` makes stops the implicit conversions once it has run.
class Base
  def to_str = "x"
  def to_int = 3
end
class P < Base; end
def try = yield rescue $!.class
p try { "a" + P.new }
if ARGV.empty?
  class P
    undef to_str
    undef to_int
  end
end
p try { File.exist?(P.new) }
p try { "a" + P.new }
p try { File.basename(P.new) }
p try { [1, 2, 3, 4][P.new] }
p try { P.new.to_str }
p P.new.respond_to?(:to_str)
q = nil
p try { "a" + q } 
class R < Base; end
p "b" + R.new
p [1, 2, 3, 4][R.new]
# a prepend ahead of the undef answers the conversion
module M
  def to_str = "m"
end
class S < Base
  prepend M
end
if ARGV.empty?
  class S
    undef to_str
  end
end
p try { "a" + S.new }
p try { File.basename(S.new) }
