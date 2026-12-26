# An included hook defines a method in its base. The include runs only
# when ARGV is not empty, so CRuby has no zz here; the hook's copy used to
# define zz anyway. Refused now.
module M
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end
class K
  include M if ARGV.any?
end
p K.new.respond_to?(:zz), K.method_defined?(:zz)
