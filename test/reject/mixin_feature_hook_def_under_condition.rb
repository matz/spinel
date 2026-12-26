# The same for an append_features hook that calls super and then defines a
# method in its base: refused when the include may not run.
module M
  def self.append_features(base)
    super
    base.class_eval { def zz = 1 }
  end
end
class K
  include M if ARGV.any?
end
p K.new.respond_to?(:zz)
