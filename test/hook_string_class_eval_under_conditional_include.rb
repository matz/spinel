module M
  def self.included(base)
    base.class_eval 'def zz; end'
  end
end
class K
  include M if ARGV.any?
end
p K.method_defined?(:zz)
