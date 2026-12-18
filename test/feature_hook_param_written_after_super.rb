# An append_features or prepend_features hook that writes its parameter
# after its super still runs the rest of its body on the includer.
module M
  def self.append_features(base)
    super
    base = "x" if ARGV.size > 99
    base.class_eval("def hi = :yes")
  end
end
class A; include M; end
p A.new.hi, A.include?(M)
module P
  def self.prepend_features(base)
    super
    base = 1 unless ARGV.size < 99
    base.class_eval("def ho = :pre")
  end
  def ho = :mod
end
class B; prepend P; end
p B.new.ho, B.ancestors.first(2)
