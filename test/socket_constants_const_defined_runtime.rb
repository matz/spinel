require "socket"
n = ARGV[0] || "AF_INET"
puts Socket::Constants.const_defined?(n)
puts Socket.const_defined?("Constants::AF_INET")
