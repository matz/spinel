class O; def respond_to?(n, ip = false) = n == :zed; end
y = ARGV.empty? ? nil : O.new
p y.respond_to?(:zed)
p y.respond_to?(:to_s)
