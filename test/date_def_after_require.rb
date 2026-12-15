class Module
  def silence_redefinition_of_method(method)
    if method_defined?(method) || private_method_defined?(method)
      alias_method :__rails_redefine, method
      alias_method method, method
    end
  end
end

require "date"

class Time
  silence_redefinition_of_method :to_time
  def to_time = :as_to_time
end

t = Time.at(0).utc
p t.to_time, t.to_date.class
