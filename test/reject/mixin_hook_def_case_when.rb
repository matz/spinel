# A hook that defines a method, for an include in a case/when arm: refused.
module M
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end
class K
  case ARGV.size
  when 3 then include M
  end
end
p K.new.respond_to?(:zz)
