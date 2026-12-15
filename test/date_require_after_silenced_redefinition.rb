class Module
  def silence_redefinition_of_method(method)
    if method_defined?(method) || private_method_defined?(method)
      alias_method method, method
    end
  end
end

class Time
  silence_redefinition_of_method :to_time

  def to_time
    self
  end
end

require "date"

p Time.at(0).utc.to_time.class
p Time.at(0).utc.to_date.to_s
p Time.at(0).utc.to_datetime.year
