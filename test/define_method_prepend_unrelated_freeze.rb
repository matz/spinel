class Other
  class_eval "Other.freeze"
end

module Wrapper
  def self.append_features(base)
    super rescue nil
  end

  def label = :ok
end

Example = Class.new { include Wrapper }
p Example.new.label
