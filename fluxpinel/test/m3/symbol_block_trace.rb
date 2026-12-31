def trace
  yield
rescue => e
  p [e.class, e.backtrace.map { |line| line.split(":in ").last }]
end

trace { [1, -5].map(&:chr) }
trace { :chr.to_proc.call(-5) }
trace { :fetch.to_proc.call({}, :absent) }
trace { [nil].map(&:upcase) }

class Hidden
  protected def chr = 42
end

trace { [Hidden.new].map(&:chr) }
