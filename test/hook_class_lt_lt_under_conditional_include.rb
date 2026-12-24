module M
  def self.included(base)
    base.class_eval { class << self; def hi; 1; end; end }
  end
end
class K
  include M if ARGV.any?
end
p K.respond_to?(:hi)
