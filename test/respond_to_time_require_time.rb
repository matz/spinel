require "time"

t = Time.at(0)
p t.respond_to?(:to_time)
p t.respond_to?(:rfc2822)
p t.respond_to?(:httpdate)
p t.respond_to?(:rfc3339)
p t.respond_to?(:no_such_time_method)
