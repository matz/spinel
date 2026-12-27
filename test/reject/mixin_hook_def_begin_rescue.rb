# A hook that defines a method, for an include in a begin body that a
# raise may leave early: refused.
module M
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end
class K
  begin
    raise "x" if ARGV.empty?
    include M
  rescue
  end
end
p K.new.respond_to?(:zz)
