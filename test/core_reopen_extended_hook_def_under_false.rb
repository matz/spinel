module Ext
  def self.extended(base)
    base.class_eval { def self.zip2 = :z }
  end
end
class Integer
  extend Ext if ARGV.any?
end
p Integer.respond_to?(:zip2)
