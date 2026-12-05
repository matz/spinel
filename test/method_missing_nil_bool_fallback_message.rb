# BasicObject#method_missing fallback for NilClass, TrueClass, and FalseClass
# names the singleton receiver (`nil`, `true`, `false`) rather than an instance.

class NilClass
  if ARGV.length > 99
    def method_missing(m, *a) = "nil:#{m}"
  end
  private def nil_secret = :shh
end

class TrueClass
  if ARGV.length > 99
    def method_missing(m, *a) = "true:#{m}"
  end
  private def true_secret = :shh
end

class FalseClass
  if ARGV.length > 99
    def method_missing(m, *a) = "false:#{m}"
  end
  private def false_secret = :shh
end

begin; nil.nope; rescue NoMethodError => e; p [:nil_u, e.message]; end
begin; nil.nil_secret; rescue NoMethodError => e; p [:nil_p, e.message]; end
begin; true.nope; rescue NoMethodError => e; p [:true_u, e.message]; end
begin; true.true_secret; rescue NoMethodError => e; p [:true_p, e.message]; end
begin; false.nope; rescue NoMethodError => e; p [:false_u, e.message]; end
begin; false.false_secret; rescue NoMethodError => e; p [:false_p, e.message]; end
