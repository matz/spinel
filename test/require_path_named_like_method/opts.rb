module Opts
  def self.included(base)
    base.extend(ClassMethods)
  end

  module ClassMethods
    def opts = 1
  end
end
