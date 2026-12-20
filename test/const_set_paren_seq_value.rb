# const_set of a value read through a parenthesized sequence names the
# class as a constant write of that sequence does.
class Job
  class << self
    const_set(:Failed, (nil; Class.new(StandardError)))
    def run
      raise Failed, "boom"
    rescue Failed => e
      "rescued #{e.message}"
    end
  end
  const_set(:Limit, (1; 10))
end
p Job.run
p Job::Limit
p Job.singleton_class::Failed.superclass
module M
  const_set(:E, (nil; Class.new(ArgumentError)))
end
begin
  raise M::E, "m"
rescue ArgumentError => e
  p [e.class.name, e.message]
end
