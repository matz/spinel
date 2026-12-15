# Reopening Module#instance_variable_get applies to module hooks with self
# bound to the module (not the includer) and supports super passthrough.

class Module
  def instance_variable_get(name) = [:mod_reopen, self, super]
end

module ReopenFeature
  @mark = :reopen_val
  def self.append_features(base)
    p [:reopen_append, instance_variable_get(:@mark), self.instance_variable_get(:@mark), @mark]
    super
  end
  def self.included(base)
    p [:reopen_included, instance_variable_get(:@mark), self.instance_variable_get(:@mark)]
  end
end

class ReopenTarget
  include ReopenFeature
end

p [:reopen_const, ReopenFeature.instance_variable_get(:@mark)]
